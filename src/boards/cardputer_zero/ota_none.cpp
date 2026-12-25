// CardputerZero: no OTA. Updates come as .deb packages, so this reports the
// installed version only; "packaged" makes the web page's Firmware tab say so
// and hide its check/install controls. Same interface as ota_update.cpp.
#include <Arduino.h>
#include "ota_update.h"
#include "status_display.h"   // CS_VERSION

void otaBegin(const Settings *) { Serial.println("[cs] ota: off (updates come as .deb packages)"); }
void otaLoop(uint32_t) {}
bool otaRequestCheck() { return false; }
bool otaRequestInstall() { return false; }
bool otaRestartPending() { return false; }

String otaStatusJson() {
    return String("{\"state\":\"idle\",\"current\":\"") + CS_VERSION +
           "\",\"latest\":null,\"updateAvailable\":false,\"checkedAgoSec\":null,\"written\":0,\"total\":0,"
           "\"error\":\"\",\"autoInstall\":false,\"supported\":false,\"wifi\":true,\"packaged\":true,"
           "\"env\":\"cardputer-zero\"}";
}

bool otaUploadBegin(const char *, char *err, size_t cap) {
    snprintf(err, cap, "no OTA on the CardputerZero: install the .deb package");
    return false;
}
bool otaUploadWrite(const uint8_t *, size_t) { return false; }
bool otaUploadEnd(char *err, size_t cap) {
    snprintf(err, cap, "no OTA on the CardputerZero: install the .deb package");
    return false;
}
void otaUploadAbort() {}
