// =============================================================================
//  pdm_types.h  -  Data structures shared between the modules
// =============================================================================
#pragma once
#include <Arduino.h>
#include "config.h"

// ---- Vibration analysis result (one per ~1 s window) -----------------------
struct AxisFeatures {
  float rms_g;      // acceleration RMS (DC removed), g
  float peak_g;     // |a| peak, g
  float crest;      // peak / rms
  float kurt;       // kurtosis (3.0 = Gaussian; >4 impulsive)
  float vel_mms;    // velocity RMS in VEL_BAND, mm/s (ISO 10816)
};

struct VibResult {
  uint32_t seq;           // window counter
  uint32_t t_ms;          // millis() at end of window
  AxisFeatures ax[3];     // X, Y, Z
  uint8_t  worst;         // axis index with highest velocity
  float    vel_mms;       // overall = max axis velocity
  float    acc_rms_g;     // of worst axis
  float    peak_g;
  float    crest;
  float    kurt;
  float    dom_hz;        // dominant spectral peak (worst axis)
  float    dom_amp_g;
  float    amp1x_g;       // amplitude at 1x, 2x, 3x running speed (needs RPM)
  float    amp2x_g;
  float    amp3x_g;
  float    df_hz;         // resolution of `spectrum`
  float    spectrum[SPECTRUM_BINS];  // peak accel amplitude, g (worst axis)
};

// ---- Machine status --------------------------------------------------------
enum MachineStatus : uint8_t {
  ST_STOPPED  = 0,
  ST_NORMAL   = 1,
  ST_WARNING  = 2,
  ST_CRITICAL = 3,
};

// Diagnostic hint bit flags
enum : uint32_t {
  HINT_UNBALANCE    = 1u << 0,
  HINT_MISALIGNMENT = 1u << 1,
  HINT_LOOSENESS    = 1u << 2,
  HINT_IMPACTING    = 1u << 3,   // bearing defect / rubbing / impacts
  HINT_OVERTEMP     = 1u << 4,
  HINT_TREND_UP     = 1u << 5,
  HINT_ISO_ZONE_C   = 1u << 6,
  HINT_ISO_ZONE_D   = 1u << 7,
  HINT_NO_TEMP      = 1u << 8,
  HINT_NO_RPM       = 1u << 9,
};

// Number of features scored against the baseline
#define NFEAT 4   // vel, acc_rms, kurtosis, crest
static const char* const FEAT_NAMES[NFEAT] = {"vel", "acc", "kurt", "crest"};

struct HealthOut {
  MachineStatus status;
  float   health;          // 0-100, smoothed
  float   anomaly;         // max positive z-score vs baseline
  float   z[NFEAT];
  bool    running;
  bool    learning;        // baseline not complete yet
  float   learnPct;        // 0-100
  char    isoZone;         // 'A'..'D'
  uint32_t hints;
};

inline const char* statusName(MachineStatus s) {
  switch (s) {
    case ST_NORMAL:   return "NORMAL";
    case ST_WARNING:  return "WARNING";
    case ST_CRITICAL: return "CRITICAL";
    default:          return "STOPPED";
  }
}
