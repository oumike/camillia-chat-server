#pragma once
// Server-side protocol logic (spec §4.4–4.5). Pure C++, no Arduino.
#include <stddef.h>
#include <stdint.h>
#include <functional>
#include "channel_store.h"
#include "cs_proto.h"

// Seq the reply should start *after*: cursor, then anchor, then everything.
uint32_t selectStart(const ChannelStore &store, const csp::Request &req);

// Seconds since the server heard m, or csp::AGE_UNKNOWN (stored before a reboot, clock unset).
uint32_t messageAgeSec(const StoredMsg &m, uint32_t nowUnix, bool timeValid, uint32_t nowUptimeSec);

struct BatchPlan { int count; bool more; };
// Up to batchSize messages after afterSeq into out; `more` if any remain beyond them.
BatchPlan planBatch(const ChannelStore &store, uint32_t afterSeq, int batchSize, StoredMsg *out);

// Packs msgs (oldest first) greedily into BATCH payloads. The final packet gets
// FLAG_LAST, plus FLAG_MORE if moreAfterBatch. n == 0 still yields one empty
// LAST packet so the node knows it was answered. Returns the packet count, or
// -1 if maxPackets is too small.
int packItems(const StoredMsg *msgs, int n, uint32_t nowUnix, bool timeValid,
              uint32_t nowUptimeSec, uint32_t epoch, bool moreAfterBatch,
              uint8_t (*packets)[csp::MAX_PAYLOAD], size_t *lens, int maxPackets);

constexpr int CS_QUEUE_CAP      = 24;
constexpr int CS_ANNOUNCE_CAP   = 8;
constexpr int CS_MAX_BATCH      = 50;
constexpr int CS_RECENT_CAP     = 32;        // remembered (from, packetId) of port-256 packets
constexpr uint32_t CS_RECENT_MS = 600000;    // ...for 10 minutes
constexpr int CS_CANCEL_CAP          = 8;        // nodes cancelled recently
constexpr uint32_t CS_CANCEL_WINDOW_MS = 120000; // ...whose requests get CANCEL, not a reply

// Life of one queued REQUEST, for the web monitor. `id` is unique per boot, never 0.
enum class ReqEvent : uint8_t {
    Queued,     // from, slot; replaces != 0 if it took a waiting request's place
    Dropped,    // queue full: from, slot; never served
    Started,    // first packet about to be built: packets, msgs, more
    Cleared,    // its channel was cleared while waiting or sending
    Discovered, // from sent a DISCOVER: mask = the slots it will be announced (bit per slot)
};
struct ReqEventInfo {
    ReqEvent kind;
    uint32_t id;
    uint32_t from = 0;
    int      slot = 0;
    uint32_t replaces = 0;
    int      packets = 0, msgs = 0;
    bool     more = false;
    uint32_t mask = 0;
};

struct ServerConfig {
    uint8_t  maxHops = 7;
    uint8_t  batchSize = 10;
    uint16_t packetGapMs = 3000;
    char     shortName[5] = "";
    uint32_t myNodeId = 0;   // REQUESTs must be addressed to us
    // Called with the store slot just before a transfer's first packet is built.
    // The device saves a dirty store here, so every seq a node sees is on flash
    // and can never be reused for a different message after a power cut.
    std::function<void(int slot)> beforeServe;
    std::function<void(const ReqEventInfo &)> onRequest;
    // A reply to a broadcast DISCOVER waits random() % (announceJitterMs + 1) ms,
    // so servers that heard the same DISCOVER don't answer on top of each other.
    uint16_t announceJitterMs = 0;
    std::function<uint32_t()> random;
};

struct Outgoing {
    uint32_t to;
    int      chanSlot;   // -1 = discovery channel
    uint8_t  hopLimit;
    uint8_t  payload[csp::MAX_PAYLOAD];
    size_t   len;
    uint32_t reqId;      // request this BATCH packet answers; 0 for an ANNOUNCE
};

class CsServer {
public:
    void begin(const ServerConfig &cfg, ChannelStore *stores, const uint32_t *chanIds,
               const char (*chanNames)[12], int chanCount);

    // chanSlot: store slot the packet decrypted on, or -1 for the discovery channel.
    // REQUESTs must be addressed to us; DISCOVERs to us or broadcast. A packet
    // already seen (same from + packetId, e.g. a relay's copy) is ignored.
    void onPacket(uint32_t from, uint32_t to, uint32_t packetId, int chanSlot, uint8_t hopsTravelled,
                  const uint8_t *payload, size_t len, uint32_t nowMs);

    // At most one packet per call, and only once the packet gap has elapsed.
    bool poll(uint32_t nowMs, uint32_t nowUnix, bool timeValid, uint32_t nowUptimeSec,
              Outgoing &out);

    // Queue an ANNOUNCE broadcast on the discovery channel (hop limit maxHops),
    // listing the first channels as for a DISCOVER without a list. False if the queue is full.
    bool announceBroadcast();

    // Forget queued and in-progress replies for a store slot (its messages were cleared).
    void clearSlot(int slot);

    // Drop a node's queued requests, stop its transfer if one is under way, and
    // send it a CANCEL (discovery channel). For CS_CANCEL_WINDOW_MS its requests
    // get another CANCEL instead of being queued. Emits nothing. Returns true if
    // anything was dropped.
    bool cancelNode(uint32_t node, uint32_t nowMs);

    int  queueLength() const { return _qLen; }
    bool busy() const        { return _txIdx < _txCount; }

    // Time of the last BATCH packet sent to a node (announces don't count).
    bool lastSentAt(uint32_t &unixTime, uint32_t &uptimeSec) const {
        if (!_everSentBatch) return false;
        unixTime = _lastSentUnix; uptimeSec = _lastSentUptime;
        return true;
    }

private:
    struct Pending { uint32_t from; int slot; uint8_t hops; csp::Request req; uint32_t id; };
    void emit(const ReqEventInfo &e) const { if (_cfg.onRequest) _cfg.onRequest(e); }
    // hasList: the DISCOVER named the client's channels, so only shared ones are announced.
    struct AnnounceTo {
        uint32_t to; uint8_t hops; bool hasList; uint8_t n;
        uint32_t ids[csp::MAX_DISCOVER_CHANNELS];
        bool waits; uint32_t dueMs;   // if waits, not sent before dueMs
    };
    void buildAnnounce(const AnnounceTo &a, csp::Announce &out) const;

    void startNext(uint32_t nowUnix, bool timeValid, uint32_t nowUptimeSec);
    bool seenRecently(uint32_t from, uint32_t packetId, uint32_t nowMs);
    int  dueAnnounce(uint32_t nowMs) const;   // index of the first ANNOUNCE ready to send, or -1

    // A node cancelled at atMs; `pending`: a CANCEL to it is waiting to go out.
    struct Cancelled { uint32_t node; uint32_t atMs; uint8_t hops; bool pending; };
    Cancelled *cancelledEntry(uint32_t node, uint32_t nowMs);
    Cancelled _cancelled[CS_CANCEL_CAP] = {};
    int       _cancelledLen = 0;

    struct Recent { uint32_t from, packetId, atMs; };
    Recent _recent[CS_RECENT_CAP];
    int    _recentNext = 0;
    int    _recentLen = 0;

    ServerConfig  _cfg;
    ChannelStore *_stores = nullptr;
    char          _shortName[5] = "";
    uint32_t      _chanIds[CS_MAX_CHANNELS] = {};
    char          _chanNames[CS_MAX_CHANNELS][12] = {};
    int           _chanCount = 0;

    Pending    _q[CS_QUEUE_CAP];
    int        _qLen = 0;
    AnnounceTo _ann[CS_ANNOUNCE_CAP];
    int        _annLen = 0;

    // Current transfer. Members, not locals: ~23 KB would overflow the 8 KB loop stack.
    StoredMsg _msgs[CS_MAX_BATCH];
    uint32_t _txTo = 0;
    int      _txSlot = 0;
    uint8_t  _txHops = 0;
    uint8_t  _tx[CS_MAX_BATCH][csp::MAX_PAYLOAD];
    size_t   _txLen[CS_MAX_BATCH];
    int      _txCount = 0;
    int      _txIdx = 0;
    uint32_t _txId = 0;
    uint32_t _nextReqId = 1;

    bool     _sentAny = false;
    bool     _everSentBatch = false;
    uint32_t _lastSentUnix = 0;
    uint32_t _lastSentUptime = 0;
    uint32_t _nextSendMs = 0;
};
