#include "health.h"
#include <Preferences.h>
#include <math.h>

// ---- Welford running statistics --------------------------------------------
struct RunStat {
  uint32_t n;
  float mean;
  float m2;
  void add(float x) {
    n++;
    float d = x - mean;
    mean += d / n;
    m2 += d * (x - mean);
  }
  float sd() const { return n > 1 ? sqrtf(m2 / (n - 1)) : 0; }
};

struct Baseline {
  uint32_t magic;
  uint32_t windows;
  RunStat  f[NFEAT];
};

static const uint32_t BL_MAGIC = 0x50444D31;   // "PDM1"
static Baseline s_bl;
static Preferences s_prefs;
static float s_healthEma = 100.0f;
static bool  s_trendUp = false;
static uint32_t s_lastSave = 0;

static void saveBaseline() {
  s_prefs.putBytes("bl", &s_bl, sizeof(s_bl));
}

void healthBegin() {
  s_prefs.begin("pdm", false);
  memset(&s_bl, 0, sizeof(s_bl));
  if (s_prefs.getBytesLength("bl") == sizeof(s_bl)) {
    s_prefs.getBytes("bl", &s_bl, sizeof(s_bl));
    if (s_bl.magic != BL_MAGIC) memset(&s_bl, 0, sizeof(s_bl));
  }
  s_bl.magic = BL_MAGIC;
}

void healthResetBaseline() {
  memset(&s_bl, 0, sizeof(s_bl));
  s_bl.magic = BL_MAGIC;
  saveBaseline();
  s_healthEma = 100.0f;
}

bool healthBaselineMean(int feat, float& mean, float& sd) {
  if (feat < 0 || feat >= NFEAT || s_bl.windows == 0) return false;
  mean = s_bl.f[feat].mean;
  sd = s_bl.f[feat].sd();
  return true;
}

void healthSetTrend(bool up) { s_trendUp = up; }

// piece-wise linear map helper
static float lerpClamp(float x, float x0, float x1, float y0, float y1) {
  if (x <= x0) return y0;
  if (x >= x1) return y1;
  return y0 + (y1 - y0) * (x - x0) / (x1 - x0);
}

static float isoScore(float v) {        // 100 (zone A) ... 0 (deep zone D)
  if (v <= ISO_AB) return lerpClamp(v, 0, ISO_AB, 100, 90);
  if (v <= ISO_BC) return lerpClamp(v, ISO_AB, ISO_BC, 90, 70);
  if (v <= ISO_CD) return lerpClamp(v, ISO_BC, ISO_CD, 70, 45);
  return lerpClamp(v, ISO_CD, ISO_CD * 2, 45, 0);
}

static float anomalyScore(float z) {    // z <= 2 is normal scatter
  if (z <= 2) return 100;
  if (z <= 6) return lerpClamp(z, 2, 6, 100, 55);
  return lerpClamp(z, 6, 12, 55, 10);
}

static float tempScore(float t) {
  if (isnan(t)) return 100;
  if (t <= TEMP_WARN_C) return 100;
  if (t <= TEMP_ALARM_C) return lerpClamp(t, TEMP_WARN_C, TEMP_ALARM_C, 85, 50);
  return lerpClamp(t, TEMP_ALARM_C, TEMP_ALARM_C + 15, 45, 10);
}

void healthUpdate(const VibResult& v, float rpm, float tempC, HealthOut& o) {
  const float feat[NFEAT] = {v.vel_mms, v.acc_rms_g, v.kurt, v.crest};

  o.running  = (rpm >= RUNNING_RPM) || (v.vel_mms >= RUNNING_VEL_MMS);
  o.learning = s_bl.windows < BASELINE_WINDOWS;
  o.learnPct = 100.0f * min<uint32_t>(s_bl.windows, BASELINE_WINDOWS) / BASELINE_WINDOWS;
  o.hints    = 0;

  // ISO zone
  if (v.vel_mms <= ISO_AB)      o.isoZone = 'A';
  else if (v.vel_mms <= ISO_BC) o.isoZone = 'B';
  else if (v.vel_mms <= ISO_CD) o.isoZone = 'C';
  else                          o.isoZone = 'D';

  if (isnan(tempC)) o.hints |= HINT_NO_TEMP;
  if (rpm <= 0)     o.hints |= HINT_NO_RPM;

  if (!o.running) {
    o.status = ST_STOPPED;
    o.anomaly = 0;
    for (int i = 0; i < NFEAT; i++) o.z[i] = 0;
    // temperature still matters when stopped
    if (!isnan(tempC) && tempC > TEMP_ALARM_C) { o.status = ST_CRITICAL; o.hints |= HINT_OVERTEMP; }
    o.health = s_healthEma;
    return;
  }

  // ---- baseline learning ------------------------------------------------------
  if (o.learning) {
    for (int i = 0; i < NFEAT; i++) s_bl.f[i].add(feat[i]);
    s_bl.windows++;
    if (s_bl.windows == BASELINE_WINDOWS || millis() - s_lastSave > 60000) {
      saveBaseline();                       // limit flash wear: once a minute
      s_lastSave = millis();
    }
  }

  // ---- anomaly z-scores (one-sided: only increases are bad) -----------------
  o.anomaly = 0;
  for (int i = 0; i < NFEAT; i++) {
    float z = 0;
    if (s_bl.windows >= 30) {               // need some statistics first
      float m = s_bl.f[i].mean;
      float sd = fmaxf(s_bl.f[i].sd(), fmaxf(0.05f * fabsf(m), 1e-4f));   // floor
      z = fmaxf(0, (feat[i] - m) / sd);
    }
    o.z[i] = z;
    if (z > o.anomaly) o.anomaly = z;
  }

  // ---- health index -------------------------------------------------------------
  float h = isoScore(v.vel_mms);
  if (!o.learning) h = fminf(h, anomalyScore(o.anomaly));
  h = fminf(h, tempScore(tempC));
  s_healthEma = 0.8f * s_healthEma + 0.2f * h;
  o.health = s_healthEma;

  // ---- rule-based diagnostic hints -------------------------------------------
  // These are classic spectrum signatures, valid only when the 1x frequency
  // (from the Hall sensor) is known and vibration is above zone A.
  bool elevated = v.vel_mms > ISO_AB;
  if (rpm > 0 && elevated && v.amp1x_g > 0) {
    float f1 = rpm / 60.0f;
    bool domIs1x = fabsf(v.dom_hz - f1) < fmaxf(1.5f, 0.05f * f1);
    if (domIs1x && v.amp2x_g < 0.5f * v.amp1x_g) o.hints |= HINT_UNBALANCE;
    if (v.amp2x_g > 0.75f * v.amp1x_g)           o.hints |= HINT_MISALIGNMENT;
    if (v.amp3x_g > 0.4f * v.amp1x_g && v.amp2x_g > 0.4f * v.amp1x_g) o.hints |= HINT_LOOSENESS;
  }
  if (v.kurt > 4.5f || v.crest > 5.0f) o.hints |= HINT_IMPACTING;
  if (!isnan(tempC) && tempC > TEMP_WARN_C) o.hints |= HINT_OVERTEMP;
  if (o.isoZone == 'C') o.hints |= HINT_ISO_ZONE_C;
  if (o.isoZone == 'D') o.hints |= HINT_ISO_ZONE_D;
  if (s_trendUp) o.hints |= HINT_TREND_UP;

  // ---- status -----------------------------------------------------------------
  bool crit = o.health < HEALTH_CRIT || o.isoZone == 'D' ||
              (!isnan(tempC) && tempC > TEMP_ALARM_C);
  bool warn = o.health < HEALTH_WARN || o.isoZone == 'C' ||
              (!isnan(tempC) && tempC > TEMP_WARN_C) || s_trendUp;
  o.status = crit ? ST_CRITICAL : (warn ? ST_WARNING : ST_NORMAL);
}
