#pragma once
// camillia-mt's Global channel: an internet-only Camillia chat on a fixed MQTT
// broker. Values copied verbatim from camillia-mt's src/global_channel.h; keep
// them in step. The server only listens there (global_monitor.cpp).
#include <stdint.h>

namespace gch {
constexpr const char *kHost = "mqtt.sumat.org";
constexpr uint16_t    kPort = 1883;   // plain TCP
constexpr const char *kUser = "meshdev";
constexpr const char *kPass = "large4cats";
constexpr const char *kRoot = "msh/US/Camillia";
// The wire channel id in the topic and ServiceEnvelope, and the store's name.
constexpr const char *kChannelName = "Global";
inline constexpr uint8_t kPsk[32] = {
    0x14, 0xc0, 0xe9, 0xde, 0xd5, 0xaf, 0x9e, 0x13, 0xb6, 0xbc, 0xda, 0xd1, 0x48, 0x8c, 0x8d, 0xe2,
    0xa1, 0x76, 0x22, 0x3b, 0xa1, 0x25, 0x76, 0x30, 0xa2, 0x2e, 0xee, 0x7e, 0x1c, 0x30, 0xfc, 0x15,
};
}  // namespace gch
