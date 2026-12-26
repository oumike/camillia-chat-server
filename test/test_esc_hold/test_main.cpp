#include <unity.h>
#include "esc_hold.h"

void setUp() {}
void tearDown() {}

void test_quick_tap_is_esc() {
    EscHold h; h.press(1000);
    TEST_ASSERT_EQUAL(EscHold::NONE, h.update(1100, true));
    TEST_ASSERT_EQUAL(EscHold::TAP, h.update(1200, false));
    TEST_ASSERT_FALSE(h.active());
}

void test_press_and_release_in_one_loop_is_a_tap() {
    EscHold h; h.press(1000);
    TEST_ASSERT_EQUAL(EscHold::TAP, h.update(1000, false));
}

void test_hold_three_seconds_quits() {
    EscHold h; h.press(1000);
    TEST_ASSERT_EQUAL(EscHold::NONE, h.update(3999, true));
    TEST_ASSERT_EQUAL(EscHold::QUIT, h.update(4000, true));
    TEST_ASSERT_FALSE(h.active());
}

void test_release_after_countdown_shows_is_cancelled() {
    EscHold h; h.press(1000);
    TEST_ASSERT_FALSE(h.countdownVisible(1499));
    TEST_ASSERT_TRUE(h.countdownVisible(1500));
    TEST_ASSERT_EQUAL(EscHold::NONE, h.update(2500, false));   // neither Esc nor quit
    TEST_ASSERT_FALSE(h.active());
    TEST_ASSERT_FALSE(h.countdownVisible(2600));
}

void test_seconds_left_counts_down() {
    EscHold h; h.press(0);
    TEST_ASSERT_EQUAL(3, h.secondsLeft(500));
    TEST_ASSERT_EQUAL(2, h.secondsLeft(1000));
    TEST_ASSERT_EQUAL(1, h.secondsLeft(2999));
}

void test_repeat_press_keeps_first_start() {
    EscHold h; h.press(1000);
    h.press(2500);   // a second press event while still held must not restart the hold
    TEST_ASSERT_EQUAL(EscHold::QUIT, h.update(4000, true));
}

void test_idle_does_nothing() {
    EscHold h;
    TEST_ASSERT_EQUAL(EscHold::NONE, h.update(5000, false));
    TEST_ASSERT_EQUAL(EscHold::NONE, h.update(9000, true));
}

void test_millis_wrap() {
    EscHold h; h.press(0xFFFFFF00u);
    TEST_ASSERT_EQUAL(EscHold::NONE, h.update(0x00000100u, true));          // 512 ms held
    TEST_ASSERT_EQUAL(EscHold::QUIT, h.update(0xFFFFFF00u + 3000u, true));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_quick_tap_is_esc);
    RUN_TEST(test_press_and_release_in_one_loop_is_a_tap);
    RUN_TEST(test_hold_three_seconds_quits);
    RUN_TEST(test_release_after_countdown_shows_is_cancelled);
    RUN_TEST(test_seconds_left_counts_down);
    RUN_TEST(test_repeat_press_keeps_first_start);
    RUN_TEST(test_idle_does_nothing);
    RUN_TEST(test_millis_wrap);
    return UNITY_END();
}
