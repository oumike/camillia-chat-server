// The CardputerZero's battery belongs to the OS (low-battery shutdown is its
// job). batteryVolts() stays 0, which battery_level.cpp reports as BATT_ABSENT.
#include "battery.h"

void batteryBegin() {}
void batteryLoop(uint32_t) {}
float batteryVolts() { return 0.0f; }
