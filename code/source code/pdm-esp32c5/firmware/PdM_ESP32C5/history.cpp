#include "history.h"
#include "config.h"
#include "pdm_types.h"
#include <math.h>

static HistPoint s_buf[HISTORY_LEN];
static size_t s_head = 0, s_count = 0;

void historyAdd(float vel, float tempC, float rpm, float health, uint8_t status) {
  HistPoint& p = s_buf[s_head];
  p.vel_cmms = (uint16_t)constrain(lroundf(vel * 100.0f), 0, 65535);
  p.temp_dC  = isnan(tempC) ? INT16_MIN : (int16_t)constrain(lroundf(tempC * 10.0f), -32000, 32000);
  p.rpm      = (uint16_t)constrain(lroundf(rpm), 0, 65535);
  p.health   = (uint8_t)constrain(lroundf(health), 0, 100);
  p.status   = status;
  s_head = (s_head + 1) % HISTORY_LEN;
  if (s_count < HISTORY_LEN) s_count++;
}

size_t historyCount() { return s_count; }

const HistPoint& historyAt(size_t i) {
  size_t start = (s_head + HISTORY_LEN - s_count) % HISTORY_LEN;
  return s_buf[(start + i) % HISTORY_LEN];
}

bool historyTrend(size_t points, float& slopePerHour, float& etaHours) {
  slopePerHour = 0;
  etaHours = NAN;
  if (s_count < 12) return false;
  size_t n0 = s_count > points ? s_count - points : 0;
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  size_t n = 0;
  for (size_t i = n0; i < s_count; i++) {
    const HistPoint& p = historyAt(i);
    if (p.status == ST_STOPPED) continue;      // ignore idle periods
    double x = (double)(i - n0) * HISTORY_PERIOD_S / 3600.0;   // hours
    double y = p.vel_cmms / 100.0;
    sx += x; sy += y; sxx += x * x; sxy += x * y; n++;
  }
  if (n < 12) return false;
  double den = n * sxx - sx * sx;
  if (fabs(den) < 1e-12) return false;
  double slope = (n * sxy - sx * sy) / den;
  double icpt  = (sy - slope * sx) / n;
  double xLast = (double)(s_count - 1 - n0) * HISTORY_PERIOD_S / 3600.0;
  double yNow  = icpt + slope * xLast;
  slopePerHour = (float)slope;
  if (slope > 1e-3 && yNow < ISO_CD) etaHours = (float)((ISO_CD - yNow) / slope);
  return true;
}
