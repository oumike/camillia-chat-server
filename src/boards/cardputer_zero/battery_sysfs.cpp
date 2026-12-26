// The CardputerZero's BQ27220 fuel gauge belongs to the kernel (bq27220
// power_supply driver), so it is read through sysfs: the first power_supply
// of type Battery (bq27220-0 so far), every 10 s. The gauge's own percentage
// and charge status are used, not the voltage curve the ESP32 boards need.
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battery.h"

namespace {
char     s_dir[96] = "";
float    s_volts = 0;
uint8_t  s_pct = 0;
uint8_t  s_state = BATT_ABSENT;
uint32_t s_nextMs = 0;
bool     s_sampled = false;

bool findDir() {
    if (s_dir[0]) return true;
    DIR *d = opendir("/sys/class/power_supply");
    if (!d) return false;
    while (struct dirent *e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        char path[160], type[16] = "";
        snprintf(path, sizeof path, "/sys/class/power_supply/%s/type", e->d_name);
        if (FILE *f = fopen(path, "r")) {
            if (!fgets(type, sizeof type, f)) type[0] = '\0';
            fclose(f);
        }
        if (!strncmp(type, "Battery", 7)) {
            snprintf(s_dir, sizeof s_dir, "/sys/class/power_supply/%s", e->d_name);
            break;
        }
    }
    closedir(d);
    return s_dir[0] != '\0';
}

bool readAttr(const char *attr, char *buf, size_t len) {
    char path[160];
    snprintf(path, sizeof path, "%s/%s", s_dir, attr);
    FILE *f = fopen(path, "r");
    if (!f) return false;
    const bool ok = fgets(buf, (int)len, f) != nullptr;
    fclose(f);
    return ok;
}

void sample() {
    char buf[32];
    if (!findDir()) {
        s_volts = 0;
        s_pct = 0;
        s_state = BATT_ABSENT;
        return;
    }
    const bool present = !readAttr("present", buf, sizeof buf) || atoi(buf) != 0;
    s_volts = readAttr("voltage_now", buf, sizeof buf) ? (float)atol(buf) / 1e6f : 0;   // microvolts
    const int pct = readAttr("capacity", buf, sizeof buf) ? atoi(buf) : 0;
    s_pct = (uint8_t)(pct < 0 ? 0 : pct > 100 ? 100 : pct);
    s_state = batteryStateFromStatus(readAttr("status", buf, sizeof buf) ? buf : nullptr, present);
}
}  // namespace

void batteryBegin() { sample(); s_sampled = true; }

void batteryLoop(uint32_t nowMs) {
    if (s_sampled && (int32_t)(nowMs - s_nextMs) < 0) return;
    s_nextMs = nowMs + 10000;
    s_sampled = true;
    sample();
}

float        batteryVolts() { return s_volts; }
uint8_t      batteryGaugePercent() { return s_pct; }
BatteryState batteryGaugeState() { return (BatteryState)s_state; }
