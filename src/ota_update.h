#pragma once
// Over-the-air updates, ported from camillia-mt's ota_update.cpp (stable channel
// only). Releases come from the camillia OTA proxy over plain HTTP:
//   GET  http://ota.camillia.sumat.org/cs-firmware/latest            GitHub release JSON (tag_name)
//   GET  .../cs-firmware/<tag>/camillia-chat-server-<env>-<tag>-ota.bin      app image
//   GET  .../cs-firmware/<tag>/camillia-chat-server-<env>-<tag>-ota.bin.sig  DER ECDSA P-256 over SHA-256
// The image streams into the idle OTA slot and is only committed after its
// signature verifies against the baked-in public key (ota_signing_pubkey.h).
//
// Network work runs on its own FreeRTOS task so the radio and web server keep
// going. The device checks once after joining WiFi and then daily; with
// Settings::otaAutoInstall it installs a newer release by itself.
#include <Arduino.h>
#include "settings.h"

void otaBegin(const Settings *settings);
// Starts the boot / daily checks and any auto-install. Call every loop.
void otaLoop(uint32_t nowMs);
// False when a check or install is already running (or WiFi is down for install).
bool otaRequestCheck();
bool otaRequestInstall();
// {"state":"idle|checking|downloading|verifying|installed|error","current":"0.5.1",
//  "latest":"v0.6.0"|null,"updateAvailable":bool,"checkedAgoSec":n|null,
//  "written":n,"total":n,"error":"...","autoInstall":bool,"supported":bool,"env":"heltec-v4"}
String otaStatusJson();
// Local push (scripts/ota-push.sh): POST /ota/upload streams an image in
// through these, with its signature as hex. Same rule as a release: the slot is
// only committed if the signature verifies against the baked-in key. Called on
// the web server's task; false (with the reason) if busy or unsupported.
bool otaUploadBegin(const char *sigHex, char *err, size_t cap);
bool otaUploadWrite(const uint8_t *data, size_t len);   // false: aborted
bool otaUploadEnd(char *err, size_t cap);                // verify, commit; restart follows
void otaUploadAbort();
// True once an image is committed; main restarts to boot it.
bool otaRestartPending();
