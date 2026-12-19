// =============================================================================
//  web_server.h  -  HTTP dashboard + JSON API
//
//   GET  /                 dashboard (single page, no internet needed)
//   GET  /api/live         latest metrics + spectrum
//   GET  /api/history      trend arrays (one point per HISTORY_PERIOD_S)
//   GET  /api/csv          history as CSV download
//   POST /api/relay?on=0|1 manual relay
//   POST /api/ack          clear a latched auto-trip
//   POST /api/autotrip?on=0|1
//   POST /api/baseline/reset
// =============================================================================
#pragma once

void webBegin();
void webLoop();
