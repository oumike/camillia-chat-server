#include "bridge_rules.h"
#include <stdio.h>
#include <string.h>

bool RecentSet::contains(uint64_t k) const {
    for (int i = 0; i < _count; i++)
        if (_k[i] == k) return true;
    return false;
}

void RecentSet::add(uint64_t k) {
    if (contains(k)) return;
    _k[_next] = k;
    _next = (_next + 1) % CAP;
    if (_count < CAP) _count++;
}

static bool readVarint(const uint8_t *p, size_t len, size_t &i, uint64_t &v) {
    v = 0;
    for (int shift = 0; i < len && shift < 64; shift += 7) {
        uint8_t b = p[i++];
        v |= (uint64_t)(b & 0x7F) << shift;
        if (!(b & 0x80)) return true;
    }
    return false;
}

bool dataOkToMqtt(const uint8_t *data, size_t len) {
    size_t i = 0;
    while (i < len) {
        uint64_t key, v;
        if (!readVarint(data, len, i, key)) return true;
        const uint32_t field = (uint32_t)(key >> 3), wire = key & 7;
        if (wire == 0) {
            if (!readVarint(data, len, i, v)) return true;
            if (field == 9) return v & 1;
        } else if (wire == 2) {
            if (!readVarint(data, len, i, v) || v > len - i) return true;
            i += (size_t)v;
        } else if (wire == 5) {
            i += 4;
        } else if (wire == 1) {
            i += 8;
        } else {
            return true;
        }
    }
    return true;
}

Uplink uplinkKind(const BridgeHdr &h, int slot, size_t rawLen, uint32_t myId, bool okToMqtt) {
    if (h.from == myId || (h.flags & BRIDGE_VIA_MQTT) || !okToMqtt) return Uplink::None;
    if (slot >= 0) return Uplink::Channel;
    if (h.channel == 0 && rawLen > 12) return Uplink::Pki;
    return Uplink::None;
}

void bridgeTopic(const char *root, const char *chan, uint32_t nodeId, char *out, size_t cap) {
    snprintf(out, cap, "%s/2/e/%s/!%08x", root, chan, (unsigned)nodeId);
}

uint32_t topicGateway(const char *topic) {
    const char *slash = strrchr(topic, '/');
    if (!slash || slash[1] != '!' || strlen(slash + 2) != 8) return 0;
    uint32_t v = 0;
    for (const char *p = slash + 2; *p; p++) {
        char c = *p;
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
              : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return 0;
        v = v << 4 | (uint32_t)d;
    }
    return v;
}

Downlink downlinkVerdict(const BridgeHdr &h, bool isPki, uint32_t topicGw, uint32_t myId,
                         bool chanMonitored, bool destHeard, bool seen) {
    if (topicGw == myId || h.from == myId) return Downlink::Echo;
    if (seen) return Downlink::Duplicate;
    if (isPki) return destHeard ? Downlink::Send : Downlink::NotLocal;
    return chanMonitored ? Downlink::Send : Downlink::NotMonitored;
}

uint8_t downlinkFlags(uint8_t flags) {
    uint8_t limit = flags & 0x07;
    if (limit > BRIDGE_MAX_HOPS) limit = BRIDGE_MAX_HOPS;
    return (uint8_t)((flags & ~0x07) | limit | BRIDGE_VIA_MQTT);
}
