#include "settings.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "channel_store.h"
#include "cs_proto.h"

void settingsDefaults(Settings &s, uint32_t nodeId) {
    memset(&s, 0, sizeof(s));
    snprintf(s.shortName, sizeof s.shortName, "%04x", (unsigned)(nodeId & 0xFFFF));
    snprintf(s.longName, sizeof s.longName, "Camillia CS %s", s.shortName);
    strcpy(s.region, "US");
    s.modemPreset = 0;   // PRESET_LONG_FAST
    s.freqSlot = 0;
    s.chanCount = 1;
    strcpy(s.ch[0].name, "LongFast");
    s.ch[0].key[0] = 0x01;
    s.ch[0].keyLen = 1;
    s.batchSize = 10;
    s.packetGapMs = 3000;
    s.maxHops = 7;
    s.mqttEnabled = false;
    s.mqttPort = 1883;
    strcpy(s.mqttRoot, "msh/US");
    strcpy(s.tz, "EST5EDT,M3.2.0,M11.1.0");
    s.displayBrightness = 160;
    s.displayDimAfterSec = 120;
    s.displayDimLevel = 0;
    s.displayPageSec = 30;
    s.otaAutoInstall = false;
    s.msgsPerChannel = CS_MSGS_PER_CHANNEL_DEFAULT;
    s.senderFilter = SENDER_FILTER_OFF;
    s.globalMonitor = true;
    s.mqttBridge = false;
}

bool settingsFromBlob(const uint8_t *blob, size_t len, uint8_t ver, Settings &out) {
    if (ver == 11) {
        if (len != sizeof(Settings)) return false;
        memcpy(&out, blob, sizeof(Settings));
        return true;
    }
    if (ver == 10) {
        if (len != SETTINGS_V10_BLOB_LEN) return false;
        settingsDefaults(out, 0);
        memcpy(&out, blob, SETTINGS_V10_END);
        return true;
    }
    if (ver == 9) {
        if (len != SETTINGS_V9_BLOB_LEN) return false;
        settingsDefaults(out, 0);
        memcpy(&out, blob, SETTINGS_V9_END);
        return true;
    }
    if (ver == 8) {
        if (len != SETTINGS_V8_BLOB_LEN) return false;
        settingsDefaults(out, 0);
        memcpy(&out, blob, SETTINGS_V8_END);
        return true;
    }
    if (ver == 7) {
        if (len != SETTINGS_V7_BLOB_LEN) return false;
        settingsDefaults(out, 0);
        memcpy(&out, blob, SETTINGS_V7_END);
        return true;
    }
    // Copy only up to the version's last field: the last blob byte(s) are tail padding.
    size_t used;
    if (ver == 6 && len == SETTINGS_V6_BLOB_LEN) used = sizeof(SettingsV6);
    else if (ver == 5 && len == SETTINGS_V5_BLOB_LEN) used = offsetof(SettingsV6, otaAutoInstall);
    else if (ver == 4 && len == SETTINGS_V4_BLOB_LEN) used = offsetof(SettingsV6, displayBrightness);
    else return false;
    SettingsV6 o;
    memset(&o, 0, sizeof o);
    memcpy(&o, blob, used);

    settingsDefaults(out, 0);
    memcpy(out.shortName, o.shortName, sizeof out.shortName);
    memcpy(out.longName, o.longName, sizeof out.longName);
    memcpy(out.region, o.region, sizeof out.region);
    out.modemPreset = o.modemPreset;
    out.freqSlot = o.freqSlot;
    out.chanCount = o.chanCount;
    memset(out.ch, 0, sizeof out.ch);
    memcpy(out.ch, o.ch, sizeof o.ch);
    out.batchSize = o.batchSize;
    out.packetGapMs = o.packetGapMs;
    out.maxHops = o.maxHops;
    out.mqttEnabled = o.mqttEnabled;
    memcpy(out.mqttHost, o.mqttHost, sizeof out.mqttHost);
    out.mqttPort = o.mqttPort;
    memcpy(out.mqttUser, o.mqttUser, sizeof out.mqttUser);
    memcpy(out.mqttPass, o.mqttPass, sizeof out.mqttPass);
    memcpy(out.mqttRoot, o.mqttRoot, sizeof out.mqttRoot);
    memcpy(out.staSsid, o.staSsid, sizeof out.staSsid);
    memcpy(out.staPass, o.staPass, sizeof out.staPass);
    memcpy(out.tz, o.tz, sizeof out.tz);
    if (ver >= 5) {
        out.displayBrightness = o.displayBrightness;
        out.displayDimAfterSec = o.displayDimAfterSec;
        out.displayDimLevel = o.displayDimLevel;
        out.displayPageSec = o.displayPageSec;
    }
    if (ver >= 6) out.otaAutoInstall = o.otaAutoInstall;
    return true;
}

static bool fail(char *err, size_t cap, const char *msg) {
    snprintf(err, cap, "%s", msg);
    return false;
}

bool settingsValidate(const Settings &s, char *err, size_t cap) {
    if (!s.shortName[0]) return fail(err, cap, "Short name is required");
    if (!s.longName[0]) return fail(err, cap, "Node name is required");
    if (s.chanCount < 1 || s.chanCount > SETTINGS_MAX_CHANNELS)
        return fail(err, cap, "Number of channels must be 1-20");
    for (int i = 0; i < s.chanCount; i++) {
        const ChannelCfg &c = s.ch[i];
        if (!c.name[0]) return fail(err, cap, "Every channel needs a name");
        if (!strcmp(c.name, csp::DISCOVERY_CHANNEL_NAME))
            return fail(err, cap, "camillia-cs is reserved for discovery");
        if (c.keyLen != 0 && c.keyLen != 1 && c.keyLen != 16 && c.keyLen != 32)
            return fail(err, cap, "Channel keys must be 1, 16 or 32 bytes");
        for (int j = 0; j < i; j++)
            if (!strcmp(c.name, s.ch[j].name)) return fail(err, cap, "Channel names must be unique");
    }
    if (s.batchSize < 1 || s.batchSize > 50) return fail(err, cap, "Batch size must be 1-50");
    if (s.packetGapMs < 500 || s.packetGapMs > 60000)
        return fail(err, cap, "Packet gap must be 500-60000 ms");
    if (s.maxHops > 7) return fail(err, cap, "Max hops must be 0-7");
    if (s.mqttEnabled && !s.mqttHost[0]) return fail(err, cap, "MQTT broker is required when MQTT is on");
    if (s.mqttBridge && !s.mqttEnabled) return fail(err, cap, "MQTT bridge needs MQTT enabled");
    if (s.displayBrightness < 10) return fail(err, cap, "Screen brightness must be 10-255");
    if (s.displayDimAfterSec > 3600) return fail(err, cap, "Dim after must be 0-3600 s");
    if (s.displayDimLevel >= s.displayBrightness) return fail(err, cap, "Dim level must be below brightness");
    if (s.displayPageSec < 10 || s.displayPageSec > 300) return fail(err, cap, "Page time must be 10-300 s");
    if (s.msgsPerChannel < CS_MSGS_PER_CHANNEL_MIN || s.msgsPerChannel > CS_MSGS_PER_CHANNEL_MAX)
        return fail(err, cap, "Messages per channel must be 10-1000");
    if (s.senderFilter > SENDER_FILTER_NAME_KEY) return fail(err, cap, "Sender filter must be 0-3");
    return true;
}

static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static int b64Val(char c) {
    const char *p = c ? strchr(kB64, c) : nullptr;
    return p ? (int)(p - kB64) : -1;
}

bool parseKeyBase64(const char *in, uint8_t key[32], uint8_t &len) {
    uint8_t out[48];
    size_t n = 0, bits = 0;
    uint32_t acc = 0;
    for (const char *p = in; *p; p++) {
        if (*p == '=') break;
        int v = b64Val(*p);
        if (v < 0) return false;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (n >= sizeof out) return false;
            out[n++] = (uint8_t)(acc >> bits);
        }
    }
    if (n != 0 && n != 1 && n != 16 && n != 32) return false;
    memcpy(key, out, n);
    len = (uint8_t)n;
    return true;
}

void formatKeyBase64(const uint8_t *key, uint8_t len, char *out, size_t cap) {
    size_t o = 0;
    for (uint8_t i = 0; i < len; i += 3) {
        uint32_t v = (uint32_t)key[i] << 16;
        if (i + 1 < len) v |= (uint32_t)key[i + 1] << 8;
        if (i + 2 < len) v |= key[i + 2];
        char quad[4] = {kB64[(v >> 18) & 63], kB64[(v >> 12) & 63],
                        i + 1 < len ? kB64[(v >> 6) & 63] : '=',
                        i + 2 < len ? kB64[v & 63] : '='};
        for (int k = 0; k < 4 && o + 1 < cap; k++) out[o++] = quad[k];
    }
    if (cap) out[o < cap ? o : cap - 1] = 0;
}
