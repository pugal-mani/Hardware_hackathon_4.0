// =============================================================================
//  health.h  -  Baseline learning, anomaly scoring and health index
//
//  Health index = min( ISO-10816 severity score,
//                      anomaly score vs. learned healthy baseline,
//                      temperature score ), then exponentially smoothed.
// =============================================================================
#pragma once
#include "pdm_types.h"

void  healthBegin();                       // loads baseline from NVS
void  healthUpdate(const VibResult& v, float rpm, float tempC, HealthOut& out);
void  healthResetBaseline();               // erase + re-learn
bool  healthBaselineMean(int feat, float& mean, float& sd);
void  healthSetTrend(bool risingToZoneD);  // from history regression
