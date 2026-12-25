#pragma once
// MQTT bridge decisions (spec 2026-12-24-mqtt-bridge-design.md). Pure C++, no
// Arduino: what goes up to the broker, what comes down onto the air, and the
// small sets that stop a packet from looping between the two.
#include <stddef.h>
#include <stdint.h>

// The header fields the rules need; device code copies them from MeshHdr.
struct BridgeHdr {
    uint32_t to, from, id;
    uint8_t  flags, channel;
};

constexpr uint8_t BRIDGE_VIA_MQTT = 0x10;     // MeshHdr.flags via_mqtt bit
constexpr uint8_t BRIDGE_MAX_HOPS = 3;        // hop limit cap for downlinked packets

// The last CAP keys added, oldest overwritten first. Re-adding a present key is a no-op.
class RecentSet {
public:
    static constexpr int CAP = 256;
    RecentSet() = default;
    bool contains(uint64_t k) const;
    void add(uint64_t k);

private:
    uint64_t _k[CAP] = {};
    int      _next = 0, _count = 0;
};

inline uint64_t packetKey(uint32_t from, uint32_t id) { return (uint64_t)from << 32 | id; }

// False only when the encoded Data carries a bitfield (field 9) with OK_TO_MQTT
// (bit 0) clear. No bitfield (pre-2.3 senders) or a malformed message: true.
bool dataOkToMqtt(const uint8_t *data, size_t len);

enum class Uplink { None, Channel, Pki };
// slot: slotForPacket() for a decrypted packet (-1 discovery, -2 none).
Uplink uplinkKind(const BridgeHdr &h, int slot, size_t rawLen, uint32_t myId, bool okToMqtt);

// "<root>/2/e/<chan>/!<8 hex>".
void bridgeTopic(const char *root, const char *chan, uint32_t nodeId, char *out, size_t cap);
// The gateway id ending a topic ("/!aabbccdd"), or 0 if there is none.
uint32_t topicGateway(const char *topic);

enum class Downlink { Send, Echo, Duplicate, NotMonitored, NotLocal };
Downlink downlinkVerdict(const BridgeHdr &h, bool isPki, uint32_t topicGw, uint32_t myId,
                         bool chanMonitored, bool destHeard, bool seen);
// Hop limit capped at BRIDGE_MAX_HOPS, hop_start and other bits kept, via_mqtt set.
uint8_t downlinkFlags(uint8_t flags);

// Whether a LoRa frame shows its sender is on this mesh: false for via-MQTT
// copies, which another gateway (or this one) put on the air.
inline bool senderIsLocal(uint8_t flags) { return !(flags & BRIDGE_VIA_MQTT); }
