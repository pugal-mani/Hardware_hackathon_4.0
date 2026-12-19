// =============================================================================
//  history.h  -  RAM ring buffer of trend points + least-squares trend /
//                time-to-alarm estimate (the "predictive" part).
// =============================================================================
#pragma once
#include <Arduino.h>

struct HistPoint {
  uint16_t vel_cmms;   // velocity, 0.01 mm/s
  int16_t  temp_dC;    // 0.1 degC, INT16_MIN = no data
  uint16_t rpm;
  uint8_t  health;     // 0-100
  uint8_t  status;
};

void   historyAdd(float vel, float tempC, float rpm, float health, uint8_t status);
size_t historyCount();
const HistPoint& historyAt(size_t i);   // 0 = oldest

// Linear regression of velocity over the last `points` running samples.
// slopePerHour in mm/s per hour. etaHours = time until ISO_CD is reached at
// that slope (NAN if not rising or already above). Returns false if too few
// points.
bool historyTrend(size_t points, float& slopePerHour, float& etaHours);
