#include <string.h>
#include <unity.h>
#include "bridge_rules.h"

void setUp() {}
void tearDown() {}

static const uint32_t ME = 0x11223344;

static BridgeHdr hdr(uint32_t from, uint8_t flags, uint8_t channel) {
    BridgeHdr h{};
    h.to = 0xFFFFFFFF;
    h.from = from;
    h.id = 0x1000;
    h.flags = flags;
    h.channel = channel;
    return h;
}

void test_recent_set_remembers_and_evicts_oldest() {
    RecentSet s;
    s.add(packetKey(1, 1));
    TEST_ASSERT_TRUE(s.contains(packetKey(1, 1)));
    TEST_ASSERT_FALSE(s.contains(packetKey(1, 2)));
    for (uint32_t i = 2; i <= 257; i++) s.add(packetKey(1, i));
    TEST_ASSERT_FALSE(s.contains(packetKey(1, 1)));
    TEST_ASSERT_TRUE(s.contains(packetKey(1, 2)));
    TEST_ASSERT_TRUE(s.contains(packetKey(1, 257)));
}

void test_recent_set_readd_does_not_evict() {
    RecentSet s;
    s.add(packetKey(9, 9));
    for (int i = 0; i < 300; i++) s.add(packetKey(9, 9));
    s.add(packetKey(1, 1));
    TEST_ASSERT_TRUE(s.contains(packetKey(9, 9)));
}

void test_ok_to_mqtt() {
    const uint8_t noBitfield[] = {0x08, 0x01, 0x12, 0x01, 0x41};
    const uint8_t clear[] = {0x08, 0x01, 0x12, 0x01, 0x41, 0x48, 0x00};
    const uint8_t set[] = {0x08, 0x01, 0x12, 0x01, 0x41, 0x48, 0x01};
    const uint8_t truncated[] = {0x08, 0x01, 0x48, 0x80};
    TEST_ASSERT_TRUE(dataOkToMqtt(noBitfield, sizeof noBitfield));
    TEST_ASSERT_FALSE(dataOkToMqtt(clear, sizeof clear));
    TEST_ASSERT_TRUE(dataOkToMqtt(set, sizeof set));
    TEST_ASSERT_TRUE(dataOkToMqtt(truncated, sizeof truncated));
}

void test_uplink_kind() {
    TEST_ASSERT_EQUAL(Uplink::Channel, uplinkKind(hdr(5, 0x63, 8), 2, 40, ME, true));
    TEST_ASSERT_EQUAL(Uplink::None, uplinkKind(hdr(ME, 0x63, 8), 2, 40, ME, true));
    TEST_ASSERT_EQUAL(Uplink::None, uplinkKind(hdr(5, 0x73, 8), 2, 40, ME, true));   // via MQTT
    TEST_ASSERT_EQUAL(Uplink::None, uplinkKind(hdr(5, 0x63, 8), 2, 40, ME, false));
    TEST_ASSERT_EQUAL(Uplink::None, uplinkKind(hdr(5, 0x63, 8), -1, 40, ME, true));  // discovery
    TEST_ASSERT_EQUAL(Uplink::None, uplinkKind(hdr(5, 0x63, 8), -2, 40, ME, true));
    TEST_ASSERT_EQUAL(Uplink::Pki, uplinkKind(hdr(5, 0x63, 0), -2, 13, ME, true));
    TEST_ASSERT_EQUAL(Uplink::None, uplinkKind(hdr(5, 0x63, 0), -2, 12, ME, true));
}

void test_bridge_topic() {
    char t[96];
    bridgeTopic("msh/US", "LongFast", 0xab, t, sizeof t);
    TEST_ASSERT_EQUAL_STRING("msh/US/2/e/LongFast/!000000ab", t);
    bridgeTopic("msh/US", "PKI", 0xa1b2c3d4, t, sizeof t);
    TEST_ASSERT_EQUAL_STRING("msh/US/2/e/PKI/!a1b2c3d4", t);
}

void test_topic_gateway() {
    TEST_ASSERT_EQUAL_HEX32(0xa1b2c3d4, topicGateway("msh/US/2/e/LongFast/!a1b2c3d4"));
    TEST_ASSERT_EQUAL_HEX32(0, topicGateway("msh/US/2/e/LongFast"));
    TEST_ASSERT_EQUAL_HEX32(0, topicGateway("msh/US/2/e/LongFast/!zz"));
    TEST_ASSERT_EQUAL_HEX32(0, topicGateway("msh/US/2/e/LongFast/!a1b2c3d4x"));
}

void test_downlink_verdict() {
    BridgeHdr h = hdr(5, 0x63, 8);
    TEST_ASSERT_EQUAL(Downlink::Send, downlinkVerdict(h, false, 7, ME, true, false, false));
    TEST_ASSERT_EQUAL(Downlink::Echo, downlinkVerdict(h, false, ME, ME, true, false, true));   // echo beats dup
    TEST_ASSERT_EQUAL(Downlink::Echo, downlinkVerdict(hdr(ME, 0x63, 8), false, 7, ME, true, false, false));
    TEST_ASSERT_EQUAL(Downlink::Duplicate, downlinkVerdict(h, false, 7, ME, true, false, true));
    TEST_ASSERT_EQUAL(Downlink::NotMonitored, downlinkVerdict(h, false, 7, ME, false, false, false));
    BridgeHdr p = hdr(5, 0x63, 0);
    TEST_ASSERT_EQUAL(Downlink::NotLocal, downlinkVerdict(p, true, 7, ME, false, false, false));
    TEST_ASSERT_EQUAL(Downlink::Send, downlinkVerdict(p, true, 7, ME, false, true, false));
}

void test_lora_heard_packet_is_not_downlinked() {
    RecentSet seen;
    BridgeHdr h = hdr(5, 0x63, 8);
    seen.add(packetKey(h.from, h.id));   // heard over LoRa, then echoed by the broker via another gateway
    TEST_ASSERT_EQUAL(Downlink::Duplicate,
                      downlinkVerdict(h, false, 7, ME, true, false, seen.contains(packetKey(h.from, h.id))));
}

void test_downlink_flags() {
    TEST_ASSERT_EQUAL_HEX8(0xF3, downlinkFlags(0xE7));   // start 7 limit 7 -> limit 3, via MQTT
    TEST_ASSERT_EQUAL_HEX8(0x72, downlinkFlags(0x62));   // start 3 limit 2 -> unchanged limit
    TEST_ASSERT_EQUAL_HEX8(0x7A, downlinkFlags(0x6A));   // want-ack bit kept
}

// A sender heard only through a via-MQTT copy is not a LoRa neighbour.
static void test_mqtt_relayed_sender_not_local() {
    TEST_ASSERT_TRUE(senderIsLocal(0x63));
    TEST_ASSERT_FALSE(senderIsLocal(0x63 | BRIDGE_VIA_MQTT));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_recent_set_remembers_and_evicts_oldest);
    RUN_TEST(test_recent_set_readd_does_not_evict);
    RUN_TEST(test_ok_to_mqtt);
    RUN_TEST(test_uplink_kind);
    RUN_TEST(test_bridge_topic);
    RUN_TEST(test_topic_gateway);
    RUN_TEST(test_downlink_verdict);
    RUN_TEST(test_lora_heard_packet_is_not_downlinked);
    RUN_TEST(test_downlink_flags);
    RUN_TEST(test_mqtt_relayed_sender_not_local);
    return UNITY_END();
}
