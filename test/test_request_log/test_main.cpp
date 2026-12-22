#include <unity.h>
#include <string.h>
#include "request_log.h"

void setUp() {}
void tearDown() {}

void test_request_runs_waiting_sending_done() {
    RequestLog log;
    log.queued(1, 0xA, 0, 0, 1000, 10);
    TEST_ASSERT_EQUAL(1, log.activeCount());
    TEST_ASSERT_EQUAL(REQ_WAITING, log.active(0).state);
    log.started(1, 3, 12, true, 1001, 11);
    TEST_ASSERT_EQUAL(REQ_SENDING, log.active(0).state);
    log.packetSent(1, true, 1002, 12);
    log.packetSent(1, true, 1005, 15);
    TEST_ASSERT_EQUAL(2, log.active(0).sent);
    log.packetSent(1, true, 1008, 18);
    TEST_ASSERT_EQUAL(0, log.activeCount());
    RequestEntry h[2];
    TEST_ASSERT_EQUAL(1, log.copyHistory(h, 2));
    TEST_ASSERT_EQUAL(REQ_DONE, h[0].state);
    TEST_ASSERT_EQUAL_UINT32(1000, h[0].rxUnix);
    TEST_ASSERT_EQUAL_UINT32(1008, h[0].endUnix);
    TEST_ASSERT_EQUAL(12, h[0].msgs);
    TEST_ASSERT_TRUE(h[0].more);
}

void test_failed_packet_ends_failed() {
    RequestLog log;
    log.queued(1, 0xA, 0, 0, 0, 0);
    log.started(1, 2, 4, false, 0, 0);
    log.packetSent(1, false, 0, 0);
    log.packetSent(1, true, 0, 0);
    RequestEntry h[1];
    TEST_ASSERT_EQUAL(1, log.copyHistory(h, 1));
    TEST_ASSERT_EQUAL(REQ_FAILED, h[0].state);
    TEST_ASSERT_EQUAL(1, h[0].sent);
    TEST_ASSERT_EQUAL(1, h[0].failed);
}

void test_replacement_keeps_place_in_line() {
    RequestLog log;
    log.queued(1, 0xA, 0, 0, 0, 0);
    log.queued(2, 0xB, 0, 0, 0, 0);
    log.queued(3, 0xA, 0, /*replaces=*/1, 5, 5);
    TEST_ASSERT_EQUAL(2, log.activeCount());
    TEST_ASSERT_EQUAL_UINT32(3, log.active(0).id);
    TEST_ASSERT_EQUAL_UINT32(2, log.active(1).id);
    RequestEntry h[1];
    TEST_ASSERT_EQUAL(1, log.copyHistory(h, 1));
    TEST_ASSERT_EQUAL_UINT32(1, h[0].id);
    TEST_ASSERT_EQUAL(REQ_REPLACED, h[0].state);
}

void test_started_moves_to_front_and_cleared_ends() {
    RequestLog log;
    log.queued(1, 0xA, 0, 0, 0, 0);
    log.queued(2, 0xB, 1, 0, 0, 0);
    log.started(2, 1, 1, false, 0, 0);
    TEST_ASSERT_EQUAL_UINT32(2, log.active(0).id);
    log.ended(1, REQ_CLEARED, 0, 0);
    TEST_ASSERT_EQUAL(1, log.activeCount());
    log.started(9, 1, 1, false, 0, 0);   // unknown id: ignored
    TEST_ASSERT_EQUAL(1, log.activeCount());
}

void test_zero_packet_transfer_fails() {
    RequestLog log;
    log.queued(1, 0xA, 0, 0, 0, 0);
    log.started(1, 0, 0, false, 0, 0);
    TEST_ASSERT_EQUAL(0, log.activeCount());
    RequestEntry h[1];
    log.copyHistory(h, 1);
    TEST_ASSERT_EQUAL(REQ_FAILED, h[0].state);
}

void test_history_keeps_newest_50() {
    RequestLog log;
    for (uint32_t i = 1; i <= 60; i++) {
        log.queued(i, i, 0, 0, 0, 0);
        log.ended(i, REQ_DROPPED, 0, 0);
    }
    RequestEntry h[REQUEST_HISTORY_CAP + 5];
    TEST_ASSERT_EQUAL(REQUEST_HISTORY_CAP, log.copyHistory(h, REQUEST_HISTORY_CAP + 5));
    TEST_ASSERT_EQUAL_UINT32(60, h[0].id);
    TEST_ASSERT_EQUAL_UINT32(11, h[REQUEST_HISTORY_CAP - 1].id);
}

void test_json_escapes_name() {
    RequestEntry e{};
    e.id = 7; e.node = 0xABCD; e.state = REQ_SENDING; e.packets = 4; e.sent = 1;
    char out[400];
    TEST_ASSERT_TRUE(requestJson(e, "Bob \"B\"", "LongFast", out, sizeof out) > 0);
    TEST_ASSERT_NOT_NULL(strstr(out, "\"node\":\"Bob \\\"B\\\"\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"nodeId\":\"!0000abcd\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"state\":\"sending\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"ch\":\"LongFast\"}"));
    TEST_ASSERT_EQUAL(0, requestJson(e, "Bob", "LongFast", out, 40));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_request_runs_waiting_sending_done);
    RUN_TEST(test_failed_packet_ends_failed);
    RUN_TEST(test_replacement_keeps_place_in_line);
    RUN_TEST(test_started_moves_to_front_and_cleared_ends);
    RUN_TEST(test_zero_packet_transfer_fails);
    RUN_TEST(test_history_keeps_newest_50);
    RUN_TEST(test_json_escapes_name);
    return UNITY_END();
}
