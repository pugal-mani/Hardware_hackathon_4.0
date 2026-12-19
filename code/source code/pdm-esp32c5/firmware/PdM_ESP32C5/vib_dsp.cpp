#include "vib_dsp.h"
#include <math.h>

static const float G_MS2 = 9.80665f;
static const int   NH = VIB_N / 2;
static_assert((VIB_N & (VIB_N - 1)) == 0, "VIB_N must be a power of two");
static_assert(NH % SPECTRUM_BINS == 0, "VIB_N/2 must be a multiple of SPECTRUM_BINS");

static float s_win[VIB_N];         // Hann window
static float s_cos[NH], s_sin[NH]; // twiddles
static float s_re[VIB_N], s_im[VIB_N];
static float s_amp[3][NH];         // per-axis amplitude spectrum, g peak
static float s_winMean, s_winMeanSq;

void dspInit() {
  double sum = 0, sumSq = 0;
  for (int n = 0; n < VIB_N; n++) {
    float w = 0.5f * (1.0f - cosf(2.0f * PI * n / VIB_N));   // periodic Hann
    s_win[n] = w;
    sum += w;
    sumSq += (double)w * w;
  }
  s_winMean = sum / VIB_N;      // coherent gain  (0.5)
  s_winMeanSq = sumSq / VIB_N;  // power gain     (0.375)
  for (int k = 0; k < NH; k++) {
    s_cos[k] = cosf(2.0f * PI * k / VIB_N);
    s_sin[k] = sinf(2.0f * PI * k / VIB_N);
  }
}

// In-place iterative radix-2 complex FFT
static void fft(float* re, float* im) {
  for (int i = 1, j = 0; i < VIB_N; i++) {
    int bit = VIB_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= VIB_N; len <<= 1) {
    int half = len >> 1, step = VIB_N / len;
    for (int i = 0; i < VIB_N; i += len) {
      for (int k = 0; k < half; k++) {
        float wr = s_cos[k * step], wi = -s_sin[k * step];
        int a = i + k, b = a + half;
        float xr = re[b] * wr - im[b] * wi;
        float xi = re[b] * wi + im[b] * wr;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr;        im[a] += xi;
      }
    }
  }
}

// Largest amplitude within +/- tol bins of the expected frequency
static float ampNear(const float* amp, float hz, float df, int tol = 2) {
  if (hz <= 0) return 0;
  int c = (int)lroundf(hz / df);
  float m = 0;
  for (int k = c - tol; k <= c + tol; k++)
    if (k >= 1 && k < NH && amp[k] > m) m = amp[k];
  return m;
}

void dspAnalyze(const int16_t* raw, float lsbPerG, float rpm, VibResult& out) {
  const float df = (float)VIB_FS_HZ / VIB_N;
  const int kLo = (int)ceilf(VEL_BAND_LO_HZ / df);
  int kHi = (int)floorf(VEL_BAND_HI_HZ / df);
  if (kHi > NH - 1) kHi = NH - 1;

  for (int a = 0; a < 3; a++) {
    // ---- time domain -------------------------------------------------------
    double mean = 0;
    for (int n = 0; n < VIB_N; n++) mean += raw[n * 3 + a];
    mean /= VIB_N;

    double m2 = 0, m4 = 0;
    float peak = 0;
    for (int n = 0; n < VIB_N; n++) {
      float g = (float)((raw[n * 3 + a] - mean) / lsbPerG);   // gravity removed
      float g2 = g * g;
      m2 += g2;
      m4 += (double)g2 * g2;
      if (fabsf(g) > peak) peak = fabsf(g);
      s_re[n] = g * G_MS2 * s_win[n];                         // m/s^2, windowed
      s_im[n] = 0;
    }
    m2 /= VIB_N;
    m4 /= VIB_N;
    AxisFeatures& f = out.ax[a];
    f.rms_g  = sqrtf((float)m2);
    f.peak_g = peak;
    f.crest  = (f.rms_g > 1e-6f) ? peak / f.rms_g : 0;
    f.kurt   = (m2 > 1e-12) ? (float)(m4 / (m2 * m2)) : 0;

    // ---- frequency domain --------------------------------------------------
    fft(s_re, s_im);
    const float norm = 2.0f / ((float)VIB_N * VIB_N * s_winMeanSq);  // one-sided mean-square
    double velMs2 = 0;
    s_amp[a][0] = 0;
    for (int k = 1; k < NH; k++) {
      float mag2 = s_re[k] * s_re[k] + s_im[k] * s_im[k];
      s_amp[a][k] = 2.0f * sqrtf(mag2) / (VIB_N * s_winMean) / G_MS2;   // g peak
      if (k >= kLo && k <= kHi) {
        float w = 2.0f * PI * k * df;
        velMs2 += (mag2 * norm) / (w * w);                               // (m/s)^2
      }
    }
    f.vel_mms = sqrtf((float)velMs2) * 1000.0f;
  }

  // ---- overall / worst axis --------------------------------------------------
  uint8_t w = 0;
  for (uint8_t a = 1; a < 3; a++)
    if (out.ax[a].vel_mms > out.ax[w].vel_mms) w = a;
  out.worst     = w;
  out.vel_mms   = out.ax[w].vel_mms;
  out.acc_rms_g = out.ax[w].rms_g;
  out.peak_g    = out.ax[w].peak_g;
  out.crest     = out.ax[w].crest;
  out.kurt      = out.ax[w].kurt;

  const float* amp = s_amp[w];
  int kMin = (int)ceilf(2.0f / df);          // ignore < 2 Hz (window leakage)
  int best = kMin;
  for (int k = kMin; k < NH; k++) if (amp[k] > amp[best]) best = k;
  // parabolic interpolation for sub-bin frequency estimate
  float delta = 0;
  if (best > 1 && best < NH - 1) {
    float l = amp[best - 1], c = amp[best], r = amp[best + 1];
    float den = l - 2 * c + r;
    if (fabsf(den) > 1e-12f) delta = 0.5f * (l - r) / den;
  }
  out.dom_hz    = (best + delta) * df;
  out.dom_amp_g = amp[best];

  float f1 = rpm / 60.0f;
  out.amp1x_g = ampNear(amp, f1, df);
  out.amp2x_g = ampNear(amp, 2 * f1, df);
  out.amp3x_g = ampNear(amp, 3 * f1, df);

  // ---- decimate spectrum for the dashboard (max-hold keeps peaks) -----------
  const int dec = NH / SPECTRUM_BINS;
  out.df_hz = df * dec;
  for (int i = 0; i < SPECTRUM_BINS; i++) {
    float m = 0;
    for (int j = 0; j < dec; j++) {
      int k = i * dec + j;
      if (k >= kMin && amp[k] > m) m = amp[k];
    }
    out.spectrum[i] = m;
  }
}
