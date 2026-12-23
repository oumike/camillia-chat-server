#include <unity.h>
#include <string.h>
#include "request_log.h"

void setUp() {}
void tearDown() {}

// One channel's reply: queued, started, every packet sent.
static void serve(RequestLog &log, uint32_t id, uint32_t node, int slot, bool more, uint32_t t, int packets = 2,
                  bool ok = true) {
    log.queued(id, node, slot, 0, 1000 + t, t);
    log.started(id, packets, 5, more, 1000 + t, t);
    for (int p = 0; p < packets; p++) log.packetSent(id, ok, 1000 + t, t);
}

void test_round_done_when_every_shared_channel_complete() {
    RequestLog log;
    log.begin(0x7);
    log.discovered(0xA, 0x5);                  // shares slots 0 and 2
    serve(log, 1, 0xA, 0, true, 10);           // "more": slot 0 not done yet
    TEST_ASSERT_EQUAL(1, log.activeCount());
    TEST_ASSERT_EQUAL(RND_BETWEEN, log.active(0).state);
    TEST_ASSERT_EQUAL_HEX32(0x0, log.active(0).doneMask);
    serve(log, 2, 0xA, 0, false, 40);
    TEST_ASSERT_EQUAL_HEX32(0x1, log.active(0).doneMask);
    serve(log, 3, 0xA, 2, false, 50);
    TEST_ASSERT_EQUAL(0, log.activeCount());
    RoundEntry h[2];
    TEST_ASSERT_EQUAL(1, log.copyHistory(h, 2));
    TEST_ASSERT_EQUAL(RND_DONE, h[0].state);
    TEST_ASSERT_EQUAL(15, h[0].msgs);
    TEST_ASSERT_EQUAL_UINT32(1010, h[0].startUnix);
    TEST_ASSERT_EQUAL_UINT32(1050, h[0].endUnix);
}

void test_unknown_node_uses_all_slots_then_learns() {
    RequestLog log;
    log.begin(0x7);
    serve(log, 1, 0xA, 0, false, 0);
    TEST_ASSERT_EQUAL_HEX32(0x7, log.active(0).totalMask);
    serve(log, 2, 0xA, 1, false, 10);
    log.tick(0, 10 + ROUND_IDLE_SEC - 1);
    TEST_ASSERT_EQUAL(1, log.activeCount());
    log.tick(0, 10 + ROUND_IDLE_SEC);          // node went quiet with all it asked for done
    TEST_ASSERT_EQUAL(0, log.activeCount());
    RoundEntry h[1];
    log.copyHistory(h, 1);
    TEST_ASSERT_EQUAL(RND_DONE, h[0].state);
    TEST_ASSERT_EQUAL_HEX32(0x3, h[0].totalMask);   // full wheel
    serve(log, 3, 0xA, 0, false, 900);         // next round expects what it asked last time
    TEST_ASSERT_EQUAL_HEX32(0x3, log.active(0).totalMask);
}

void test_quiet_mid_channel_stops_or_fails() {
    RequestLog log;
    log.begin(0x3);
    serve(log, 1, 0xA, 0, true, 0);            // more waiting, node never asks again
    serve(log, 2, 0xB, 0, false, 0, 2, false); // send failed
    log.tick(0, ROUND_IDLE_SEC);
    RoundEntry h[2];
    TEST_ASSERT_EQUAL(2, log.copyHistory(h, 2));
    TEST_ASSERT_EQUAL(RND_STOPPED, h[0].node == 0xA ? h[0].state : h[1].state);
    TEST_ASSERT_EQUAL(RND_FAILED, h[0].node == 0xB ? h[0].state : h[1].state);
}

void test_waiting_rounds_keep_line_order() {
    RequestLog log;
    log.begin(0x3);
    serve(log, 1, 0xA, 0, false, 0);           // A between channels
    log.queued(2, 0xB, 0, 0, 0, 0);
    log.queued(3, 0xC, 0, 0, 0, 0);
    log.queued(4, 0xA, 1, 0, 0, 0);            // A asks its next channel: behind C
    TEST_ASSERT_EQUAL_HEX32(0xB, log.active(0).node);
    TEST_ASSERT_EQUAL_HEX32(0xC, log.active(1).node);
    TEST_ASSERT_EQUAL_HEX32(0xA, log.active(2).node);
    log.queued(5, 0xB, 0, /*replaces=*/2, 0, 0);
    TEST_ASSERT_EQUAL_HEX32(0xB, log.active(0).node);
    TEST_ASSERT_EQUAL_UINT32(5, log.active(0).reqId);
    log.started(4, 1, 1, false, 0, 0);         // sending goes first
    TEST_ASSERT_EQUAL_HEX32(0xA, log.active(0).node);
    TEST_ASSERT_EQUAL(RND_SENDING, log.active(0).state);
}

void test_asked_again_while_sending_waits_behind() {
    RequestLog log;
    log.begin(0x3);
    log.queued(1, 0xA, 0, 0, 0, 0);
    log.started(1, 2, 3, false, 0, 0);
    log.queued(2, 0xA, 1, 0, 0, 0);
    log.packetSent(1, true, 0, 0);
    log.packetSent(1, true, 0, 0);
    TEST_ASSERT_EQUAL(RND_WAITING, log.active(0).state);
    TEST_ASSERT_EQUAL(1, log.active(0).slot);
    log.started(2, 1, 1, false, 0, 0);
    log.packetSent(2, true, 0, 0);
    TEST_ASSERT_EQUAL(0, log.activeCount());
}

void test_cleared_dropped_and_zero_packets_end_round() {
    RequestLog log;
    log.begin(0x3);
    log.queued(1, 0xA, 0, 0, 0, 0);
    log.ended(1, RND_CLEARED, 0, 0);
    log.queued(2, 0xB, 0, 0, 0, 0);
    log.ended(2, RND_DROPPED, 0, 0);
    log.queued(3, 0xC, 0, 0, 0, 0);
    log.started(3, 0, 0, false, 0, 0);
    TEST_ASSERT_EQUAL(0, log.activeCount());
    RoundEntry h[3];
    TEST_ASSERT_EQUAL(3, log.copyHistory(h, 3));
    TEST_ASSERT_EQUAL(RND_FAILED, h[0].state);
    TEST_ASSERT_EQUAL(RND_DROPPED, h[1].state);
    TEST_ASSERT_EQUAL(RND_CLEARED, h[2].state);
}

void test_cancel_ends_active_round() {
    RequestLog log;
    log.begin(0x3);
    serve(log, 1, 0xA, 0, false, 10);               // between channels
    log.queued(2, 0xB, 0, 0, 0, 20);
    TEST_ASSERT_FALSE(log.cancel(0xC, 0, 30));
    TEST_ASSERT_TRUE(log.cancel(0xA, 0, 30));
    TEST_ASSERT_EQUAL(1, log.activeCount());
    TEST_ASSERT_EQUAL_HEX32(0xB, log.active(0).node);
    RoundEntry h[1];
    TEST_ASSERT_EQUAL(1, log.copyHistory(h, 1));
    TEST_ASSERT_EQUAL(RND_CANCELLED, h[0].state);
    TEST_ASSERT_EQUAL_STRING("cancelled", roundStateName(h[0].state));
}

void test_history_keeps_newest_50() {
    RequestLog log;
    log.begin(0x1);
    for (uint32_t i = 1; i <= 60; i++) serve(log, i, i, 0, false, 0);
    RoundEntry h[REQUEST_HISTORY_CAP + 5];
    TEST_ASSERT_EQUAL(REQUEST_HISTORY_CAP, log.copyHistory(h, REQUEST_HISTORY_CAP + 5));
    TEST_ASSERT_EQUAL_HEX32(60, h[0].node);
    TEST_ASSERT_EQUAL_HEX32(11, h[REQUEST_HISTORY_CAP - 1].node);
}

void test_json_lists_channels_and_escapes_name() {
    RoundEntry e{};
    e.node = 0xABCD; e.state = RND_SENDING; e.totalMask = 0x5; e.doneMask = 0x1; e.slot = 2;
    const char *names[] = {"LongFast", "x", "camillia"};
    char out[600];
    TEST_ASSERT_TRUE(roundJson(e, "Bob \"B\"", names, 3, out, sizeof out) > 0);
    TEST_ASSERT_NOT_NULL(strstr(out, "\"node\":\"Bob \\\"B\\\"\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"nodeId\":\"!0000abcd\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"total\":2,\"done\":1"));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"ch\":\"camillia\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"chans\":[{\"n\":\"LongFast\",\"d\":1},{\"n\":\"camillia\",\"d\":0}]}"));
    TEST_ASSERT_EQUAL(0, roundJson(e, "Bob", names, 3, out, 200));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_round_done_when_every_shared_channel_complete);
    RUN_TEST(test_unknown_node_uses_all_slots_then_learns);
    RUN_TEST(test_quiet_mid_channel_stops_or_fails);
    RUN_TEST(test_waiting_rounds_keep_line_order);
    RUN_TEST(test_asked_again_while_sending_waits_behind);
    RUN_TEST(test_cleared_dropped_and_zero_packets_end_round);
    RUN_TEST(test_cancel_ends_active_round);
    RUN_TEST(test_history_keeps_newest_50);
    RUN_TEST(test_json_lists_channels_and_escapes_name);
    return UNITY_END();
}
