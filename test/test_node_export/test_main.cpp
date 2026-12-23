#include <unity.h>
#include <stdlib.h>
#include <string.h>
#include "node_export.h"

void setUp() {}
void tearDown() {}

void test_merges_tables_newest_first() {
    NodeNames names;
    PeerKeys keys;
    TEST_ASSERT_TRUE(names.begin(malloc));
    TEST_ASSERT_TRUE(keys.begin(malloc));
    uint8_t k[32];
    memset(k, 7, sizeof k);
    names.update(0xA, "Alpha", "AL", 10000);   // heard 90 s before now
    names.update(0xB, "Bravo", "BR", 50000);
    keys.update(0xA, k, 70000);                // A's key is newer than its name
    keys.update(0xC, k, 20000);                // key only
    NodeExport out[NODE_EXPORT_CAP];
    int n = nodeExportList(names, keys, 100000, out, NODE_EXPORT_CAP);
    TEST_ASSERT_EQUAL(3, n);
    TEST_ASSERT_EQUAL_HEX32(0xA, out[0].id);
    TEST_ASSERT_EQUAL_UINT32(30, out[0].ageSec);
    TEST_ASSERT_NOT_NULL(out[0].key);
    TEST_ASSERT_EQUAL_HEX32(0xB, out[1].id);
    TEST_ASSERT_NULL(out[1].key);
    TEST_ASSERT_EQUAL_HEX32(0xC, out[2].id);
    TEST_ASSERT_EQUAL_STRING("", out[2].longName);
}

void test_json_fields() {
    uint8_t k[32] = {};
    k[0] = 1;
    NodeExport e{0xABCD, 60, "Bob \"B\"", "BOB", k};
    char out[300];
    TEST_ASSERT_TRUE(nodeExportJson(e, true, 1000, out, sizeof out) > 0);
    TEST_ASSERT_NOT_NULL(strstr(out, "{\"id\":\"!0000abcd\",\"lastHeardUnix\":940,\"lastHeardAgoSec\":60,"));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"longName\":\"Bob \\\"B\\\"\",\"shortName\":\"BOB\""));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"publicKey\":\"AQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=\"}"));
    e.key = nullptr;
    TEST_ASSERT_TRUE(nodeExportJson(e, false, 1000, out, sizeof out) > 0);
    TEST_ASSERT_NOT_NULL(strstr(out, "\"lastHeardUnix\":null"));
    TEST_ASSERT_NOT_NULL(strstr(out, "\"publicKey\":null}"));
    TEST_ASSERT_EQUAL(0, nodeExportJson(e, false, 1000, out, 30));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_merges_tables_newest_first);
    RUN_TEST(test_json_fields);
    return UNITY_END();
}
