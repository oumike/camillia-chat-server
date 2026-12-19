#pragma once
// Listen-only connection to camillia-mt's Global channel (global_channel.h):
// subscribe, decrypt with Global's key, hand decoded packets to the caller.
// This module never publishes.
#include <Arduino.h>
#include <functional>
#include "mesh_proto.h"
#include "settings.h"

void globalBegin(const Settings &s, uint32_t myNodeId, std::function<void(const MeshPacket &)> onPacket);
void globalLoop(uint32_t nowMs);
const char *globalState();   // "off", "no wifi", "connecting", "connected"
// Envelopes received / decrypted with Global's key, since boot.
void globalCounters(uint32_t &received, uint32_t &decrypted);
