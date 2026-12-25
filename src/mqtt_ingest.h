#pragma once
// MQTT (spec §5.7): subscribe to the monitored channels' topics, decode +
// decrypt each ServiceEnvelope, hand decrypted packets to the caller. With the
// MQTT bridge on (settings.mqttBridge) it also publishes envelopes and hands
// every downlinked envelope to the caller to put on the air.
#include <functional>
#include "mesh_proto.h"
#include "settings.h"

void mqttBegin(const Settings &s, uint32_t myNodeId, std::function<void(const MeshPacket &)> onPacket);
void mqttLoop(uint32_t nowMs);
const char *mqttState();   // "off", "no wifi", "connecting", "connected"
// Envelopes received / decrypted with a monitored channel key, since boot.
#include <Arduino.h>
String mqttDiagJson();   // why envelopes were dropped
void mqttCounters(uint32_t &received, uint32_t &decrypted);

// Bridge: publish one frame, still encrypted, as a ServiceEnvelope on
// <root>/2/e/<chanName>/!<node id>. False unless the bridge is on and connected.
bool mqttPublishEnvelope(const MeshHdr &hdr, const uint8_t *cipher, size_t len, float snr, int32_t rssi,
                         const char *chanName);
// Bridge: every envelope received (channel or PKI topic), before the ingest
// path decrypts it. topicGw is the gateway id ending the topic, 0 if none.
using DownlinkFn = void (*)(const MeshHdr &hdr, const uint8_t *cipher, size_t len, const char *chanName,
                            uint32_t topicGw);
void mqttSetDownlink(DownlinkFn fn);
