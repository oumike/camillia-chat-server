#include <unity.h>
#include "web_port.h"

void setUp() {}
void tearDown() {}

static void ok(const char *s, uint16_t want) {
    uint16_t p = 0;
    TEST_ASSERT_TRUE_MESSAGE(webPortParse(s, p), s);
    TEST_ASSERT_EQUAL_UINT16(want, p);
}
static void bad(const char *s) {
    uint16_t p = 1234;
    TEST_ASSERT_FALSE_MESSAGE(webPortParse(s, p), s);
    TEST_ASSERT_EQUAL_UINT16(1234, p);
}

void test_accepts_ports() { ok("18766", 18766); ok("1", 1); ok("65535", 65535); ok("080", 80); }
void test_rejects_others() {
    bad(""); bad("0"); bad("65536"); bad("80a"); bad("-1"); bad(" 80"); bad("999999999999");
    uint16_t p = 0;
    TEST_ASSERT_FALSE(webPortParse(nullptr, p));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_accepts_ports);
    RUN_TEST(test_rejects_others);
    return UNITY_END();
}
