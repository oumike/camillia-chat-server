#pragma once
// Battery voltage, sampled every 10 s. One implementation per board, chosen by
// build_src_filter in platformio.ini: battery_adc.cpp (Heltec V4, switched
// divider on BATT_ADC_PIN), battery_ads1115.cpp (Wio Tracker L2, ADS1115), and
// src/boards/<name>/ for envs/*.ini boards with a gauge or no battery sense.
#include <stdint.h>

void batteryBegin();
void batteryLoop(uint32_t nowMs);
float batteryVolts();   // smoothed; 0 until the first sample

#if defined(DEVICE_CARDPUTER_ZERO)
// The kernel fuel gauge's own reading (src/boards/cardputer_zero/battery_sysfs.cpp),
// used in place of batteryPercentFromVolts / batteryStateFromVolts.
#include "battery_level.h"
uint8_t      batteryGaugePercent();
BatteryState batteryGaugeState();
#endif
