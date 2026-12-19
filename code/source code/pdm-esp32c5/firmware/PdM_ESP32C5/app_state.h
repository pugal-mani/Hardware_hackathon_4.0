// =============================================================================
//  app_state.h  -  Live state owned by loop(); read by the web server and UI.
//  Only the vibration task writes VibResult, and it hands it over under a
//  mutex (see PdM_ESP32C5.ino), so everything here is single-threaded.
// =============================================================================
#pragma once
#include "pdm_types.h"

struct AppState {
  VibResult vib;
  bool      vibValid = false;
  HealthOut health{};
  float     rpm = 0;
  float     tempC = NAN;
  float     vbat = NAN;
  float     mpuDieC = NAN;
  float     trendSlope = 0;      // mm/s per hour
  float     etaHours = NAN;      // time to ISO zone D at current trend
  bool      relayManual = false;
  bool      tripLatched = false;
  bool      autoTrip = RELAY_AUTOTRIP_DEFAULT;
  bool      relayOut = false;
  bool      mpuOk = false;
  bool      oledOk = false;
  bool      apMode = false;
  uint32_t  fifoOverflows = 0;
  uint8_t   mpuWho = 0;
  String    ip;
};

extern AppState g;

// actions requested from the dashboard
void appSetRelay(bool on);
void appAckTrip();
void appSetAutoTrip(bool on);
void appResetBaseline();
