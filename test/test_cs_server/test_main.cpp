#include <unity.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cs_server.h"

using namespace csp;

static uint32_t s_rand = 500;
static uint32_t fakeRandom() { return ++s_rand; }

static ChannelStore *storeWith(int n, int textLen = 5) {
    ChannelStore *s = new ChannelStore();
    s->begin(malloc, fakeRandom);
    char text[CS_MAX_TEXT + 1];
    memset(text, 't', textLen); text[textLen] = 0;
    for (int i = 1; i <= n; i++) s->add(0xAB, (uint32_t)i, text, textLen, 1700000000, 5, 0);
    return s;
}

void setUp() {}
void tearDown() {}

// ── Task 4: since-selection and batch packing ───────────────────

void test_since_uses_cursor_when_epoch_matches() {
    ChannelStore *s = storeWith(10);
    Request r{s->epoch(), 6, 0xAB, 2};
    TEST_ASSERT_EQUAL_UINT32(6, selectStart(*s, r));
    delete s;
}

void test_since_uses_anchor_when_epoch_differs() {
    ChannelStore *s = storeWith(10);
    Request r{s->epoch() + 1, 6, 0xAB, 3};
    TEST_ASSERT_EQUAL_UINT32(3, selectStart(*s, r));
    delete s;
}

void test_since_everything_when_nothing_matches() {
    ChannelStore *s = storeWith(10);
    Request r{0, 0, 0x99, 77};
    TEST_ASSERT_EQUAL_UINT32(s->tailSeq() - 1, selectStart(*s, r));
    Request none{0, 0, 0, 0};
    TEST_ASSERT_EQUAL_UINT32(s->tailSeq() - 1, selectStart(*s, none));
    delete s;
}

void test_since_cursor_beyond_head_falls_back() {
    ChannelStore *s = storeWith(10);
    Request r{s->epoch(), s->headSeq() + 5, 0xAB, 4};
    TEST_ASSERT_EQUAL_UINT32(4, selectStart(*s, r));   // anchor
    Request r2{s->epoch(), s->headSeq() + 5, 0, 0};
    TEST_ASSERT_EQUAL_UINT32(s->tailSeq() - 1, selectStart(*s, r2));  // everything
    delete s;
}

void test_since_cursor_older_than_tail_sends_everything_held() {
    ChannelStore *s = storeWith(260);   // tail is 11
    Request r{s->epoch(), 3, 0, 0};
    TEST_ASSERT_EQUAL_UINT32(10, selectStart(*s, r));
    delete s;
}

void test_plan_batch_sets_more() {
    ChannelStore *s = storeWith(25);
    StoredMsg out[10];
    BatchPlan p = planBatch(*s, 0, 10, out);
    TEST_ASSERT_EQUAL(10, p.count);
    TEST_ASSERT_TRUE(p.more);
    p = planBatch(*s, out[9].seq, 10, out);
    TEST_ASSERT_EQUAL(10, p.count);
    TEST_ASSERT_TRUE(p.more);
    p = planBatch(*s, out[9].seq, 10, out);
    TEST_ASSERT_EQUAL(5, p.count);
    TEST_ASSERT_FALSE(p.more);
    delete s;
}

void test_pack_respects_payload_limit() {
    ChannelStore *s = storeWith(10, 150);
    StoredMsg msgs[10];
    s->copyAfter(0, msgs, 10);
    uint8_t packets[16][MAX_PAYLOAD];
    size_t lens[16];
    int np = packItems(msgs, 10, 1700000100, true, 100, s->epoch(), true, packets, lens, 16);
    TEST_ASSERT_EQUAL(10, np);   // 150-byte texts do not pair up
    uint32_t nextSeq = 1;
    for (int i = 0; i < np; i++) {
        TEST_ASSERT_LESS_OR_EQUAL(MAX_PAYLOAD, lens[i]);
        BatchHeader h; Item items[8]; uint8_t n;
        TEST_ASSERT_TRUE(decodeBatch(packets[i], lens[i], h, items, 8, n));
        for (int k = 0; k < n; k++) TEST_ASSERT_EQUAL_UINT32(nextSeq++, items[k].seq);
        bool last = (i == np - 1);
        TEST_ASSERT_EQUAL(last, (h.flags & FLAG_LAST) != 0);
        TEST_ASSERT_EQUAL(last, (h.flags & FLAG_MORE) != 0);
        TEST_ASSERT_TRUE(h.flags & FLAG_TIME_VALID);
        TEST_ASSERT_EQUAL_UINT32(1700000100, h.serverTime);
        TEST_ASSERT_EQUAL_UINT32(100, items[0].ageSec);
    }
    TEST_ASSERT_EQUAL_UINT32(11, nextSeq);
    delete s;
}

void test_pack_short_messages_share_a_packet() {
    ChannelStore *s = storeWith(10, 4);   // 12 + 10 x (17 + 4) = 222 bytes
    StoredMsg msgs[10];
    s->copyAfter(0, msgs, 10);
    uint8_t packets[16][MAX_PAYLOAD];
    size_t lens[16];
    TEST_ASSERT_EQUAL(1, packItems(msgs, 10, 0, false, 0, 1, false, packets, lens, 16));
    delete s;
}

void test_pack_age_unknown_after_reboot() {
    StoredMsg m{};
    m.seq = 1; m.rxUnix = 0; m.rxUptimeSec = 0; m.textLen = 1; m.text[0] = 'x';
    StoredMsg live = m;
    live.seq = 2; live.rxUptimeSec = 40;
    StoredMsg both[2] = {m, live};
    uint8_t packets[2][MAX_PAYLOAD];
    size_t lens[2];
    TEST_ASSERT_EQUAL(1, packItems(both, 2, 0, false, 100, 1, false, packets, lens, 2));
    BatchHeader h; Item items[2]; uint8_t n;
    TEST_ASSERT_TRUE(decodeBatch(packets[0], lens[0], h, items, 2, n));
    TEST_ASSERT_EQUAL_UINT32(AGE_UNKNOWN, items[0].ageSec);
    TEST_ASSERT_EQUAL_UINT32(60, items[1].ageSec);
    TEST_ASSERT_FALSE(h.flags & FLAG_TIME_VALID);
}

void test_pack_empty_sends_one_last_packet() {
    uint8_t packets[1][MAX_PAYLOAD];
    size_t lens[1];
    TEST_ASSERT_EQUAL(1, packItems(nullptr, 0, 0, false, 0, 9, false, packets, lens, 1));
    BatchHeader h; Item items[1]; uint8_t n;
    TEST_ASSERT_TRUE(decodeBatch(packets[0], lens[0], h, items, 1, n));
    TEST_ASSERT_EQUAL(0, n);
    TEST_ASSERT_EQUAL(FLAG_FIRST | FLAG_LAST, h.flags);
    TEST_ASSERT_EQUAL_UINT32(9, h.epoch);
}

void test_pack_never_exceeds_radio_limit() {
    // Two items totalling 187 bytes of text: 12 + 2*17 + 187 = 233 would fit the
    // old 233 limit but not the radio (255 - 16 header - 8 Data framing = 231).
    StoredMsg m[2] = {};
    m[0].seq = 1; m[0].textLen = 100; memset(m[0].text, 'a', 100);
    m[1].seq = 2; m[1].textLen = 87;  memset(m[1].text, 'b', 87);
    uint8_t packets[4][MAX_PAYLOAD];
    size_t lens[4];
    int np = packItems(m, 2, 0, false, 0, 1, false, packets, lens, 4);
    TEST_ASSERT_EQUAL(2, np);
    for (int i = 0; i < np; i++) TEST_ASSERT_LESS_OR_EQUAL(231, lens[i]);
}

void test_pack_first_flag_only_on_first_packet() {
    ChannelStore *s = storeWith(10, 150);
    StoredMsg msgs[10];
    s->copyAfter(0, msgs, 10);
    uint8_t packets[16][MAX_PAYLOAD];
    size_t lens[16];
    int np = packItems(msgs, 10, 0, false, 0, 1, false, packets, lens, 16);
    for (int i = 0; i < np; i++) {
        BatchHeader h; Item items[8]; uint8_t n;
        TEST_ASSERT_TRUE(decodeBatch(packets[i], lens[i], h, items, 8, n));
        TEST_ASSERT_EQUAL(i == 0, (h.flags & FLAG_FIRST) != 0);
    }
    TEST_ASSERT_EQUAL(1, packItems(nullptr, 0, 0, false, 0, 1, false, packets, lens, 16));
    BatchHeader h; Item items[1]; uint8_t n;
    decodeBatch(packets[0], lens[0], h, items, 1, n);
    TEST_ASSERT_EQUAL(FLAG_FIRST | FLAG_LAST, h.flags);
    delete s;
}

// ── Task 5: CsServer queue, hops, pacing ─────────────────────────

static constexpr uint32_t ME = 0x5E5E5E5E;
static uint32_t s_pktId = 1;

struct Rig {
    ChannelStore *stores;
    uint32_t ids[3] = {0x11111111, 0x22222222, 0x33333333};
    char names[3][12] = {"LongFast", "camillia", "third"};
    CsServer server;
    Rig(int msgs, int textLen, uint8_t maxHops = 7, uint8_t batch = 10, uint16_t gap = 3000) {
        stores = new ChannelStore[3];
        for (int c = 0; c < 3; c++) stores[c].begin(malloc, fakeRandom);
        char text[CS_MAX_TEXT + 1];
        memset(text, 'q', textLen); text[textLen] = 0;
        for (int i = 1; i <= msgs; i++) stores[0].add(0xAB, (uint32_t)i, text, textLen, 0, 5, 0);
        ServerConfig cfg;
        cfg.maxHops = maxHops; cfg.batchSize = batch; cfg.packetGapMs = gap;
        strcpy(cfg.shortName, "CSRV");
        cfg.myNodeId = ME;
        server.begin(cfg, stores, ids, names, 2);
    }
    ~Rig() { delete[] stores; }
    void request(uint32_t from, int slot, uint8_t hops, uint32_t cursor, uint32_t nowMs = 0,
                 uint32_t to = ME, uint32_t pktId = 0) {
        Request r{stores[slot].epoch(), cursor, 0, 0};
        uint8_t buf[MAX_PAYLOAD];
        size_t n = encodeRequest(r, buf, sizeof buf);
        server.onPacket(from, to, pktId ? pktId : s_pktId++, slot, hops, buf, n, nowMs);
    }
    void discover(uint32_t from, uint8_t hops, uint32_t to = 0xFFFFFFFF, uint32_t pktId = 0,
                  const uint32_t *ids = nullptr, uint8_t nIds = 0, uint32_t nowMs = 0) {
        uint8_t buf[MAX_PAYLOAD];
        size_t n = encodeDiscover(buf, sizeof buf, ids, nIds);
        server.onPacket(from, to, pktId ? pktId : s_pktId++, -1, hops, buf, n, nowMs);
    }
    bool poll(uint32_t nowMs, Outgoing &o) { return server.poll(nowMs, 0, false, nowMs / 1000, o); }
};

static void decodeOut(const Outgoing &o, BatchHeader &h, Item *items, uint8_t &n) {
    TEST_ASSERT_TRUE(decodeBatch(o.payload, o.len, h, items, 16, n));
}

void test_discover_yields_announce() {
    Rig rig(0, 5);
    rig.discover(0xC0FFEE, 2);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_EQUAL_HEX32(0xC0FFEE, o.to);
    TEST_ASSERT_EQUAL(-1, o.chanSlot);
    TEST_ASSERT_EQUAL(2, o.hopLimit);
    Announce a;
    TEST_ASSERT_TRUE(decodeAnnounce(o.payload, o.len, a));
    TEST_ASSERT_EQUAL_STRING("CSRV", a.shortName);
    TEST_ASSERT_EQUAL(2, a.count);
    TEST_ASSERT_EQUAL_HEX32(0x11111111, a.ch[0].id);
    TEST_ASSERT_EQUAL_STRING("camillia", a.ch[1].name);
    TEST_ASSERT_FALSE(rig.poll(10000, o));
}

void test_announce_broadcast_once() {
    Rig rig(0, 5, 5);
    TEST_ASSERT_TRUE(rig.server.announceBroadcast());
    TEST_ASSERT_TRUE(rig.server.announceBroadcast());   // already queued: not sent twice
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_EQUAL_HEX32(0xFFFFFFFF, o.to);
    TEST_ASSERT_EQUAL(-1, o.chanSlot);
    TEST_ASSERT_EQUAL(5, o.hopLimit);
    Announce a;
    TEST_ASSERT_TRUE(decodeAnnounce(o.payload, o.len, a));
    TEST_ASSERT_EQUAL(2, a.count);
    TEST_ASSERT_FALSE(rig.poll(10000, o));
}

void test_discover_list_announces_shared_channels() {
    Rig rig(0, 5);
    const uint32_t mine[] = {0x99999999, 0x22222222};
    rig.discover(0xC0FFEE, 1, 0xFFFFFFFF, 0, mine, 2);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    Announce a;
    TEST_ASSERT_TRUE(decodeAnnounce(o.payload, o.len, a));
    TEST_ASSERT_EQUAL(1, a.count);
    TEST_ASSERT_EQUAL_HEX32(0x22222222, a.ch[0].id);
    TEST_ASSERT_EQUAL_STRING("camillia", a.ch[0].name);
}

// 20 channels: a listing client gets its shared ones even past the 10th; an old
// client (no list) gets the first 10.
void test_announce_beyond_ten_channels() {
    ChannelStore *stores = new ChannelStore[CS_MAX_CHANNELS];
    uint32_t ids[CS_MAX_CHANNELS];
    char names[CS_MAX_CHANNELS][12];
    for (int i = 0; i < CS_MAX_CHANNELS; i++) {
        stores[i].begin(malloc, fakeRandom);
        ids[i] = 0x1000u + (uint32_t)i;
        snprintf(names[i], sizeof names[i], "ch%d", i);
    }
    ServerConfig cfg;
    cfg.myNodeId = ME;
    CsServer *server = new CsServer();
    server->begin(cfg, stores, ids, names, CS_MAX_CHANNELS);

    uint8_t buf[MAX_PAYLOAD];
    const uint32_t mine[] = {0x1000u + 15, 0x1000u + 3, 0x1000u + 19};
    size_t n = encodeDiscover(buf, sizeof buf, mine, 3);
    server->onPacket(0xA, 0xFFFFFFFF, s_pktId++, -1, 0, buf, n, 0);
    n = encodeDiscover(buf, sizeof buf);
    server->onPacket(0xB, 0xFFFFFFFF, s_pktId++, -1, 0, buf, n, 0);

    Outgoing o;
    Announce a;
    TEST_ASSERT_TRUE(server->poll(0, 0, false, 0, o));
    TEST_ASSERT_EQUAL_HEX32(0xA, o.to);
    TEST_ASSERT_TRUE(decodeAnnounce(o.payload, o.len, a));
    TEST_ASSERT_EQUAL(3, a.count);
    TEST_ASSERT_EQUAL_STRING("ch3", a.ch[0].name);
    TEST_ASSERT_EQUAL_STRING("ch15", a.ch[1].name);
    TEST_ASSERT_EQUAL_STRING("ch19", a.ch[2].name);

    TEST_ASSERT_TRUE(server->poll(10000, 0, false, 10, o));
    TEST_ASSERT_EQUAL_HEX32(0xB, o.to);
    TEST_ASSERT_TRUE(decodeAnnounce(o.payload, o.len, a));
    TEST_ASSERT_EQUAL(MAX_ANNOUNCE_CHANNELS, a.count);
    TEST_ASSERT_EQUAL_STRING("ch9", a.ch[9].name);

    // Requests on a slot past the 10th are served.
    Request r{stores[15].epoch(), 0, 0, 0};
    n = encodeRequest(r, buf, sizeof buf);
    server->onPacket(0xA, ME, s_pktId++, 15, 0, buf, n, 20000);
    TEST_ASSERT_EQUAL(1, server->queueLength());
    delete server;
    delete[] stores;
}

void test_ignores_beyond_max_hops() {
    Rig rig(5, 5, /*maxHops=*/3);
    rig.request(0xA, 0, 4, 0);
    TEST_ASSERT_EQUAL(0, rig.server.queueLength());
    rig.discover(0xB, 4);
    Outgoing o;
    TEST_ASSERT_FALSE(rig.poll(0, o));
}

void test_ignores_request_on_discovery_or_unused_slot() {
    Rig rig(5, 5);
    Request r{0, 0, 0, 0};
    uint8_t buf[MAX_PAYLOAD];
    size_t n = encodeRequest(r, buf, sizeof buf);
    rig.server.onPacket(0xA, ME, 901, -1, 0, buf, n, 0);
    rig.server.onPacket(0xA, ME, 902, 2, 0, buf, n, 0);   // slot 2 exists but chanCount is 2
    TEST_ASSERT_EQUAL(0, rig.server.queueLength());
}

void test_reply_hop_limit_matches_request() {
    Rig rig(3, 5, /*maxHops=*/7);
    rig.request(0xA, 0, 2, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_EQUAL(2, o.hopLimit);
    TEST_ASSERT_EQUAL(0, o.chanSlot);
    TEST_ASSERT_EQUAL_HEX32(0xA, o.to);
}

void test_request_paced_by_gap() {
    Rig rig(25, 150);   // 150-byte texts: one item per packet
    rig.request(0xA, 0, 0, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_FALSE(rig.poll(2999, o));
    TEST_ASSERT_TRUE(rig.poll(3000, o));
    uint32_t t = 3000;
    BatchHeader h; Item items[16]; uint8_t n;
    int packets = 2;
    while (true) {
        decodeOut(o, h, items, n);
        if (h.flags & FLAG_LAST) break;
        t += 3000;
        TEST_ASSERT_TRUE(rig.poll(t, o));
        packets++;
    }
    TEST_ASSERT_EQUAL(10, packets);
    TEST_ASSERT_TRUE(h.flags & FLAG_MORE);
    TEST_ASSERT_EQUAL_UINT32(10, items[n - 1].seq);
    TEST_ASSERT_FALSE(rig.server.busy());
}

void test_queue_capacity_24() {
    Rig rig(5, 5);
    for (uint32_t i = 0; i < 25; i++) rig.request(0x100 + i, 0, 0, 0);
    TEST_ASSERT_EQUAL(24, rig.server.queueLength());
}

void test_queue_replaces_duplicate_requester() {
    Rig rig(20, 4);   // a 10-message batch fits one packet
    rig.request(0xB, 0, 0, 0);    // occupies the server first
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    rig.request(0xA, 0, 0, 0);
    rig.request(0xA, 0, 0, 15);   // continuation replaces the queued request
    TEST_ASSERT_EQUAL(1, rig.server.queueLength());
    TEST_ASSERT_TRUE(rig.poll(3000, o));
    TEST_ASSERT_EQUAL_HEX32(0xA, o.to);
    BatchHeader h; Item items[16]; uint8_t n;
    decodeOut(o, h, items, n);
    TEST_ASSERT_EQUAL_UINT32(16, items[0].seq);
    TEST_ASSERT_EQUAL(5, n);
}

void test_serves_fifo_one_at_a_time() {
    Rig rig(25, 150);
    rig.request(0xA, 0, 0, 0);
    rig.request(0xB, 0, 0, 0);
    Outgoing o;
    uint32_t t = 0;
    int forA = 0;
    bool sawB = false;
    while (rig.poll(t, o) || rig.server.busy() || rig.server.queueLength()) {
        if (o.to == 0xA) { TEST_ASSERT_FALSE(sawB); forA++; }
        if (o.to == 0xB) sawB = true;
        t += 3000;
        if (t > 200000) break;
    }
    TEST_ASSERT_EQUAL(10, forA);
    TEST_ASSERT_TRUE(sawB);
}

void test_last_sent_at_tracks_batch_packets() {
    Rig rig(3, 5);
    uint32_t unixTime = 1, up = 1;
    TEST_ASSERT_FALSE(rig.server.lastSentAt(unixTime, up));
    rig.discover(0xB, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.server.poll(0, 1700000000, true, 50, o));   // announce only
    TEST_ASSERT_FALSE(rig.server.lastSentAt(unixTime, up));
    rig.request(0xA, 0, 0, 0);
    TEST_ASSERT_TRUE(rig.server.poll(5000, 1700000077, true, 77, o));
    TEST_ASSERT_TRUE(rig.server.lastSentAt(unixTime, up));
    TEST_ASSERT_EQUAL_UINT32(1700000077, unixTime);
    TEST_ASSERT_EQUAL_UINT32(77, up);
}

void test_clear_slot_drops_pending_and_active() {
    Rig rig(25, 150);
    rig.request(0xA, 0, 0, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));          // transfer to A on slot 0 under way
    rig.request(0xB, 0, 0, 0);                 // queued, slot 0
    rig.request(0xC, 1, 0, 0);                 // queued, slot 1
    rig.server.clearSlot(0);
    TEST_ASSERT_FALSE(rig.server.busy());
    TEST_ASSERT_EQUAL(1, rig.server.queueLength());
    TEST_ASSERT_TRUE(rig.poll(3000, o));
    TEST_ASSERT_EQUAL_HEX32(0xC, o.to);
    TEST_ASSERT_EQUAL(1, o.chanSlot);
}

void test_cancel_node_drops_its_queue_and_transfer() {
    Rig rig(25, 150);
    rig.request(0xA, 0, 0, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));          // transfer to A under way
    rig.request(0xA, 1, 0, 0);                 // A queued again, slot 1
    rig.request(0xB, 0, 0, 0);
    TEST_ASSERT_FALSE(rig.server.cancelNode(0xC, 0));
    TEST_ASSERT_TRUE(rig.server.cancelNode(0xA, 0));
    TEST_ASSERT_FALSE(rig.server.busy());
    TEST_ASSERT_EQUAL(1, rig.server.queueLength());
    TEST_ASSERT_TRUE(rig.poll(3000, o));            // the CANCELs go first
    TEST_ASSERT_TRUE(rig.poll(6000, o));
    TEST_ASSERT_TRUE(rig.poll(9000, o));
    TEST_ASSERT_EQUAL_HEX32(0xB, o.to);
    TEST_ASSERT_EQUAL(0, o.chanSlot);
}

static bool isCancel(const Outgoing &o) { return decodeCancel(o.payload, o.len); }

void test_cancel_tells_the_node() {
    Rig rig(25, 150);
    rig.request(0xA, 0, 3, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    rig.request(0xB, 0, 0, 0);
    rig.server.cancelNode(0xA, 1000);
    TEST_ASSERT_FALSE(rig.poll(2999, o));          // still inside the packet gap
    TEST_ASSERT_TRUE(rig.poll(3000, o));
    TEST_ASSERT_TRUE(isCancel(o));
    TEST_ASSERT_EQUAL_HEX32(0xA, o.to);
    TEST_ASSERT_EQUAL(-1, o.chanSlot);             // discovery channel
    TEST_ASSERT_EQUAL(3, o.hopLimit);              // as far as its request came
    TEST_ASSERT_EQUAL(0u, o.reqId);
    TEST_ASSERT_TRUE(rig.poll(6000, o));
    TEST_ASSERT_FALSE(isCancel(o));
    TEST_ASSERT_EQUAL_HEX32(0xB, o.to);
}

void test_cancel_reaches_a_node_between_requests() {
    Rig rig(0, 5, /*maxHops=*/5);
    TEST_ASSERT_FALSE(rig.server.cancelNode(0xA, 0));   // nothing queued, still told
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_TRUE(isCancel(o));
    TEST_ASSERT_EQUAL_HEX32(0xA, o.to);
    TEST_ASSERT_EQUAL(5, o.hopLimit);              // hops unknown: max hops
    TEST_ASSERT_FALSE(rig.poll(3000, o));
}

static int s_events = 0;

void test_requests_inside_cancel_window_get_cancel_again() {
    Rig rig(5, 5);
    s_events = 0;
    ServerConfig cfg;
    cfg.myNodeId = ME;
    cfg.onRequest = [](const ReqEventInfo &) { s_events++; };
    rig.server.begin(cfg, rig.stores, rig.ids, rig.names, 2);
    rig.server.cancelNode(0xA, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));              // the first CANCEL
    rig.request(0xA, 0, 2, 0, 10000);              // already on the air
    rig.request(0xA, 1, 2, 0, 11000);
    TEST_ASSERT_EQUAL(0, rig.server.queueLength());
    TEST_ASSERT_EQUAL(0, s_events);                // no new catch-up for the log
    TEST_ASSERT_TRUE(rig.poll(12000, o));
    TEST_ASSERT_TRUE(isCancel(o));
    TEST_ASSERT_EQUAL(2, o.hopLimit);
    TEST_ASSERT_FALSE(rig.poll(15000, o));         // two requests, one CANCEL
    rig.request(0xA, 0, 2, 0, CS_CANCEL_WINDOW_MS);   // window over: served
    TEST_ASSERT_EQUAL(1, rig.server.queueLength());
    TEST_ASSERT_EQUAL(1, s_events);
}

void test_ignores_request_addressed_to_other_node() {
    Rig rig(5, 5);
    rig.request(0xA, 0, 0, 0, 0, /*to=*/0x99999999);
    TEST_ASSERT_EQUAL(0, rig.server.queueLength());
}

void test_discover_broadcast_or_to_me_only() {
    Rig rig(0, 5);
    rig.discover(0xA, 0, /*to=*/0x99999999);
    Outgoing o;
    TEST_ASSERT_FALSE(rig.poll(0, o));
    rig.discover(0xA, 0, /*to=*/ME);
    TEST_ASSERT_TRUE(rig.poll(0, o));
}

void test_relayed_duplicate_request_ignored_after_dequeue() {
    Rig rig(3, 5);
    rig.request(0xA, 0, 0, 0, 0, ME, 777);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));              // served, LAST
    rig.request(0xA, 0, 1, 0, 1000, ME, 777);      // relay's copy of the same packet
    TEST_ASSERT_EQUAL(0, rig.server.queueLength());
    TEST_ASSERT_FALSE(rig.poll(5000, o));
}

void test_relayed_duplicate_discover_ignored() {
    Rig rig(0, 5);
    rig.discover(0xA, 0, 0xFFFFFFFF, 55);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    rig.discover(0xA, 1, 0xFFFFFFFF, 55);
    TEST_ASSERT_FALSE(rig.poll(5000, o));
}

void test_request_matching_active_transfer_ignored() {
    Rig rig(25, 150);
    rig.request(0xA, 0, 0, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));              // transfer to A on slot 0 under way
    rig.request(0xA, 0, 0, 0);                     // new packet id, same node + slot
    TEST_ASSERT_EQUAL(0, rig.server.queueLength());
}

void test_before_serve_called_before_first_packet() {
    Rig rig(3, 5);
    static int calls = 0, lastSlot = -1;
    calls = 0; lastSlot = -1;
    ServerConfig cfg;
    strcpy(cfg.shortName, "CSRV");
    cfg.myNodeId = ME;
    cfg.beforeServe = [](int slot) { calls++; lastSlot = slot; };
    rig.server.begin(cfg, rig.stores, rig.ids, rig.names, 2);
    rig.stores[1].add(0xAB, 1, "x", 1, 0, 5, 0);
    rig.request(0xA, 1, 0, 0);
    TEST_ASSERT_EQUAL(0, calls);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_EQUAL(1, calls);
    TEST_ASSERT_EQUAL(1, lastSlot);
}

static uint32_t s_jitterRand = 0;

static void beginJittered(Rig &rig, uint16_t jitterMs, uint32_t randValue) {
    s_jitterRand = randValue;
    ServerConfig cfg;
    strcpy(cfg.shortName, "CSRV");
    cfg.myNodeId = ME;
    cfg.announceJitterMs = jitterMs;
    cfg.random = []() { return s_jitterRand; };
    rig.server.begin(cfg, rig.stores, rig.ids, rig.names, 2);
}

// Several servers hear the same broadcast DISCOVER: a random wait keeps
// their ANNOUNCEs from landing on top of each other.
void test_broadcast_discover_reply_waits_random_delay() {
    Rig rig(0, 5);
    beginJittered(rig, 2000, 4000 + 1234);   // 5234 % 2001 = 1232
    rig.discover(0xA, 1, 0xFFFFFFFF, 0, nullptr, 0, /*nowMs=*/100);
    Outgoing o;
    TEST_ASSERT_FALSE(rig.poll(1331, o));
    TEST_ASSERT_TRUE(rig.poll(1332, o));
    TEST_ASSERT_EQUAL_HEX32(0xA, o.to);
}

void test_discover_to_me_replies_without_delay() {
    Rig rig(0, 5);
    beginJittered(rig, 2000, 1500);
    rig.discover(0xA, 1, ME, 0, nullptr, 0, 100);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(100, o));
}

void test_waiting_announce_does_not_hold_up_a_transfer() {
    Rig rig(3, 5);
    beginJittered(rig, 2000, 1500);
    rig.discover(0xB, 1, 0xFFFFFFFF, 0, nullptr, 0, 0);
    rig.request(0xA, 0, 0, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_EQUAL_HEX32(0xA, o.to);       // the batch, not the ANNOUNCE
    TEST_ASSERT_TRUE(rig.poll(3000, o));
    TEST_ASSERT_EQUAL_HEX32(0xB, o.to);
}

// A DISCOVER heard directly (0 hops) still gets a reply a relay may repeat,
// in case the direct copy is lost.
void test_direct_discover_reply_hop_limit_at_least_one() {
    Rig rig(0, 5);
    rig.discover(0xA, 0);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_EQUAL(1, o.hopLimit);
}

static ReqEventInfo s_ev[16];
static int s_evN = 0;

void test_request_events_follow_a_transfer() {
    Rig rig(3, 5);
    ServerConfig cfg;
    strcpy(cfg.shortName, "CSRV");
    cfg.myNodeId = ME;
    s_evN = 0;
    cfg.onRequest = [](const ReqEventInfo &e) { if (s_evN < 16) s_ev[s_evN++] = e; };
    rig.server.begin(cfg, rig.stores, rig.ids, rig.names, 2);
    rig.request(0xA, 0, 0, 0);
    rig.request(0xB, 0, 0, 0);
    rig.request(0xA, 0, 0, 0);                     // replaces A's waiting request
    TEST_ASSERT_EQUAL(3, s_evN);
    TEST_ASSERT_TRUE(s_ev[0].kind == ReqEvent::Queued);
    TEST_ASSERT_EQUAL_HEX32(0xA, s_ev[0].from);
    TEST_ASSERT_EQUAL_UINT32(s_ev[0].id, s_ev[2].replaces);
    TEST_ASSERT_NOT_EQUAL(s_ev[0].id, s_ev[2].id);
    Outgoing o;
    TEST_ASSERT_TRUE(rig.poll(0, o));
    TEST_ASSERT_TRUE(s_ev[3].kind == ReqEvent::Started);
    TEST_ASSERT_EQUAL_UINT32(s_ev[2].id, s_ev[3].id);
    TEST_ASSERT_EQUAL(1, s_ev[3].packets);
    TEST_ASSERT_EQUAL(3, s_ev[3].msgs);
    TEST_ASSERT_EQUAL_UINT32(s_ev[2].id, o.reqId);
    rig.server.clearSlot(0);                       // B still waiting
    TEST_ASSERT_TRUE(s_ev[4].kind == ReqEvent::Cleared);
    TEST_ASSERT_EQUAL_UINT32(s_ev[1].id, s_ev[4].id);
    TEST_ASSERT_TRUE(rig.server.announceBroadcast());
    TEST_ASSERT_TRUE(rig.poll(5000, o));
    TEST_ASSERT_EQUAL_UINT32(0, o.reqId);
}

void test_request_event_dropped_when_queue_full() {
    Rig rig(3, 5);
    ServerConfig cfg;
    cfg.myNodeId = ME;
    s_evN = 0;
    static int dropped;
    dropped = 0;
    cfg.onRequest = [](const ReqEventInfo &e) { if (e.kind == ReqEvent::Dropped) dropped++; };
    rig.server.begin(cfg, rig.stores, rig.ids, rig.names, 2);
    for (uint32_t n = 1; n <= CS_QUEUE_CAP + 2; n++) rig.request(n, 0, 0, 0);
    TEST_ASSERT_EQUAL(2, dropped);
}

void test_discover_event_names_shared_slots() {
    Rig rig(0, 5);
    ServerConfig cfg;
    cfg.myNodeId = ME;
    s_evN = 0;
    cfg.onRequest = [](const ReqEventInfo &e) { if (s_evN < 16) s_ev[s_evN++] = e; };
    rig.server.begin(cfg, rig.stores, rig.ids, rig.names, 2);
    const uint32_t mine[] = {0x99999999, 0x22222222};
    rig.discover(0xC0FFEE, 1, 0xFFFFFFFF, 0, mine, 2);
    rig.discover(0xBEEF, 1);                       // no list: every announced slot
    TEST_ASSERT_EQUAL(2, s_evN);
    TEST_ASSERT_TRUE(s_ev[0].kind == ReqEvent::Discovered);
    TEST_ASSERT_EQUAL_HEX32(0xC0FFEE, s_ev[0].from);
    TEST_ASSERT_EQUAL_HEX32(0x2, s_ev[0].mask);
    TEST_ASSERT_EQUAL_HEX32(0x3, s_ev[1].mask);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_since_uses_cursor_when_epoch_matches);
    RUN_TEST(test_since_uses_anchor_when_epoch_differs);
    RUN_TEST(test_since_everything_when_nothing_matches);
    RUN_TEST(test_since_cursor_beyond_head_falls_back);
    RUN_TEST(test_since_cursor_older_than_tail_sends_everything_held);
    RUN_TEST(test_plan_batch_sets_more);
    RUN_TEST(test_pack_respects_payload_limit);
    RUN_TEST(test_pack_short_messages_share_a_packet);
    RUN_TEST(test_pack_age_unknown_after_reboot);
    RUN_TEST(test_pack_empty_sends_one_last_packet);
    RUN_TEST(test_pack_never_exceeds_radio_limit);
    RUN_TEST(test_discover_yields_announce);
    RUN_TEST(test_announce_broadcast_once);
    RUN_TEST(test_discover_list_announces_shared_channels);
    RUN_TEST(test_announce_beyond_ten_channels);
    RUN_TEST(test_ignores_beyond_max_hops);
    RUN_TEST(test_ignores_request_on_discovery_or_unused_slot);
    RUN_TEST(test_reply_hop_limit_matches_request);
    RUN_TEST(test_request_paced_by_gap);
    RUN_TEST(test_queue_capacity_24);
    RUN_TEST(test_queue_replaces_duplicate_requester);
    RUN_TEST(test_serves_fifo_one_at_a_time);
    RUN_TEST(test_last_sent_at_tracks_batch_packets);
    RUN_TEST(test_clear_slot_drops_pending_and_active);
    RUN_TEST(test_cancel_node_drops_its_queue_and_transfer);
    RUN_TEST(test_cancel_tells_the_node);
    RUN_TEST(test_cancel_reaches_a_node_between_requests);
    RUN_TEST(test_requests_inside_cancel_window_get_cancel_again);
    RUN_TEST(test_ignores_request_addressed_to_other_node);
    RUN_TEST(test_discover_broadcast_or_to_me_only);
    RUN_TEST(test_relayed_duplicate_request_ignored_after_dequeue);
    RUN_TEST(test_relayed_duplicate_discover_ignored);
    RUN_TEST(test_request_matching_active_transfer_ignored);
    RUN_TEST(test_pack_first_flag_only_on_first_packet);
    RUN_TEST(test_before_serve_called_before_first_packet);
    RUN_TEST(test_request_events_follow_a_transfer);
    RUN_TEST(test_request_event_dropped_when_queue_full);
    RUN_TEST(test_discover_event_names_shared_slots);
    RUN_TEST(test_broadcast_discover_reply_waits_random_delay);
    RUN_TEST(test_discover_to_me_replies_without_delay);
    RUN_TEST(test_waiting_announce_does_not_hold_up_a_transfer);
    RUN_TEST(test_direct_discover_reply_hop_limit_at_least_one);
    return UNITY_END();
}
