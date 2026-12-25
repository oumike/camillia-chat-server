#include <unity.h>
#include <string.h>
#include "port_prompt.h"

void setUp() {}
void tearDown() {}

static PortPrompt::Result type(PortPrompt &p, const char *keys, uint16_t &out) {
    PortPrompt::Result r = PortPrompt::NONE;
    for (const char *k = keys; *k; k++) r = p.key(*k, out);
    return r;
}

void test_opens_with_current_port() {
    PortPrompt p;
    TEST_ASSERT_FALSE(p.isOpen());
    p.open(18766);
    TEST_ASSERT_TRUE(p.isOpen());
    TEST_ASSERT_EQUAL_STRING("18766", p.text());
    TEST_ASSERT_FALSE(p.invalid());
}

void test_edit_and_save() {
    PortPrompt p; p.open(18766);
    uint16_t out = 0;
    TEST_ASSERT_EQUAL(PortPrompt::NONE, type(p, "\b\b\b\b\b8080", out));
    TEST_ASSERT_EQUAL_STRING("8080", p.text());
    TEST_ASSERT_EQUAL(PortPrompt::SAVED, p.key('\r', out));
    TEST_ASSERT_EQUAL_UINT16(8080, out);
    TEST_ASSERT_FALSE(p.isOpen());
}

void test_at_most_five_digits_and_digits_only() {
    PortPrompt p; p.open(1);
    uint16_t out = 0;
    type(p, "\b123456x", out);
    TEST_ASSERT_EQUAL_STRING("12345", p.text());
}

void test_invalid_port_stays_open() {
    PortPrompt p; p.open(1);
    uint16_t out = 7;
    TEST_ASSERT_EQUAL(PortPrompt::NONE, type(p, "\b0\r", out));
    TEST_ASSERT_TRUE(p.isOpen());
    TEST_ASSERT_TRUE(p.invalid());
    TEST_ASSERT_EQUAL_UINT16(7, out);
    TEST_ASSERT_EQUAL(PortPrompt::NONE, type(p, "\b\b70000\r", out));
    TEST_ASSERT_TRUE(p.invalid());
    TEST_ASSERT_EQUAL(PortPrompt::NONE, type(p, "\b\b\b\b\b\r", out));   // empty
    TEST_ASSERT_TRUE(p.invalid());
    p.key('9', out);   // editing clears the error
    TEST_ASSERT_FALSE(p.invalid());
}

void test_escape_cancels() {
    PortPrompt p; p.open(18766);
    uint16_t out = 5;
    TEST_ASSERT_EQUAL(PortPrompt::CANCELLED, p.key(0x1b, out));
    TEST_ASSERT_FALSE(p.isOpen());
    TEST_ASSERT_EQUAL_UINT16(5, out);
}

void test_keys_ignored_when_closed() {
    PortPrompt p;
    uint16_t out = 5;
    TEST_ASSERT_EQUAL(PortPrompt::NONE, p.key('\r', out));
    TEST_ASSERT_EQUAL(PortPrompt::NONE, p.key(0x1b, out));
    TEST_ASSERT_EQUAL_UINT16(5, out);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_opens_with_current_port);
    RUN_TEST(test_edit_and_save);
    RUN_TEST(test_at_most_five_digits_and_digits_only);
    RUN_TEST(test_invalid_port_stays_open);
    RUN_TEST(test_escape_cancels);
    RUN_TEST(test_keys_ignored_when_closed);
    return UNITY_END();
}
