// =============================================================================
//  vib_dsp.h  -  Vibration feature extraction
//    time domain : RMS, peak, crest factor, kurtosis
//    freq domain : Hann-windowed radix-2 FFT, velocity RMS (ISO 10816 band)
//                  by spectral integration, dominant peak, 1x/2x/3x amplitudes
// =============================================================================
#pragma once
#include "pdm_types.h"

void dspInit();

// raw: interleaved X,Y,Z int16 samples, VIB_N triplets.
// rpm: current shaft speed (0 if unknown) for 1x/2x/3x extraction.
void dspAnalyze(const int16_t* raw, float lsbPerG, float rpm, VibResult& out);
