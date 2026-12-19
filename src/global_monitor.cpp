#include "global_monitor.h"
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <string.h>
#include "global_channel.h"

static bool         s_on = false;
static WiFiClient   s_net;
static PubSubClient s_mqtt(s_net);
static std::function<void(const MeshPacket &)> s_onPacket;
static char     s_clientId[32];
static uint32_t s_nextTryMs = 0;
static uint32_t s_backoffMs = 5000;
static constexpr uint32_t kMaxBackoffMs = 300000;
static uint32_t s_rxCount = 0, s_decCount = 0;

static void onMessage(char *, uint8_t *payload, unsigned int len) {
    s_rxCount++;
    MeshPacket pkt{};
    uint8_t cipher[240];
    size_t cipherLen = 0;
    char chan[16];
    if (!decodeServiceEnvelope(payload, len, pkt.hdr, cipher, sizeof cipher, cipherLen, chan, sizeof chan))
        return;
    // Only Global's own channel traffic: not PKI DMs, not empty packets.
    if (strcmp(chan, gch::kChannelName) != 0 || pkt.hdr.channel == 0 || cipherLen == 0) return;

    uint8_t plain[256];
    // AES-CTR: encrypting the ciphertext with the same key and nonce decrypts it.
    if (!encryptPayload(pkt.hdr.id, pkt.hdr.from, gch::kPsk, sizeof gch::kPsk, cipher, plain, cipherLen))
        return;
    const uint8_t *pay = nullptr;
    size_t payLen = 0;
    if (!decodeData(plain, cipherLen, pkt.portnum, pay, payLen, pkt.requestId, pkt.wantResponse) || !pay ||
        payLen > sizeof pkt.payload)
        return;
    s_decCount++;
    memcpy(pkt.payload, pay, payLen);
    pkt.payloadLen = payLen;
    pkt.decrypted = true;
    pkt.chanIdx = -1;   // not a configured channel
    pkt.rxMs = millis();
    if (s_onPacket) s_onPacket(pkt);
}

void globalBegin(const Settings &s, uint32_t myNodeId, std::function<void(const MeshPacket &)> onPacket) {
    s_on = s.globalMonitor;
    s_onPacket = onPacket;
    snprintf(s_clientId, sizeof s_clientId, "camillia-csg-%08x", (unsigned)myNodeId);
    if (!s_on) return;
    s_mqtt.setServer(gch::kHost, gch::kPort);
    s_mqtt.setCallback(onMessage);
    s_mqtt.setBufferSize(1024);
    s_mqtt.setSocketTimeout(5);
    s_net.setTimeout(5);
}

static void connect(uint32_t nowMs) {
    Serial.println("[cs] global connecting");
    if (!s_mqtt.connect(s_clientId, gch::kUser, gch::kPass)) {
        Serial.printf("[cs] global connect failed (state %d), retry in %lus\n", s_mqtt.state(),
                      (unsigned long)(s_backoffMs / 1000));
        s_nextTryMs = nowMs + s_backoffMs;
        s_backoffMs = s_backoffMs * 2 > kMaxBackoffMs ? kMaxBackoffMs : s_backoffMs * 2;
        return;
    }
    s_backoffMs = 5000;
    char topic[96];
    snprintf(topic, sizeof topic, "%s/2/e/%s/#", gch::kRoot, gch::kChannelName);
    bool sub = s_mqtt.subscribe(topic);
    Serial.printf("[cs] global subscribe %s\n", sub ? "ok" : "FAILED");
}

void globalLoop(uint32_t nowMs) {
    if (!s_on || WiFi.status() != WL_CONNECTED) return;
    if (s_mqtt.connected()) {
        s_mqtt.loop();
        return;
    }
    if ((int32_t)(nowMs - s_nextTryMs) >= 0) connect(nowMs);
}

void globalCounters(uint32_t &received, uint32_t &decrypted) {
    received = s_rxCount;
    decrypted = s_decCount;
}

const char *globalState() {
    if (!s_on) return "off";
    if (WiFi.status() != WL_CONNECTED) return "no wifi";
    return s_mqtt.connected() ? "connected" : "connecting";
}
