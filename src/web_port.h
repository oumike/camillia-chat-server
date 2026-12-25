#pragma once
// The web config's TCP port. ESP32 boards always use 80. The CardputerZero
// shares its network with other apps, so there it is a setting of its own
// (NVS cs/webPort, set on the device's screen), outside the Settings blob.
#include <stdint.h>

constexpr uint16_t WEB_PORT_DEFAULT      = 80;
constexpr uint16_t WEB_PORT_ZERO_DEFAULT = 18766;

// Decimal digits only, 1-65535. False leaves out unchanged.
bool webPortParse(const char *s, uint16_t &out);

// Device only (web_port_nvs.cpp): the port to listen on, and storing a new one.
uint16_t webPortLoad();
void     webPortSave(uint16_t port);
