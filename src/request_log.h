#pragma once
// Catch-up rounds for the web System Monitor: a node asks for each channel it
// shares with the server, one REQUEST at a time (several for a channel with
// "more"). Rounds in progress plus the last REQUEST_HISTORY_CAP finished ones.
// Fed from CsServer's onRequest events plus each packet's send result; times
// come from the caller. RAM only. Pure C++, no Arduino.
#include <stddef.h>
#include <stdint.h>

enum RoundState : uint8_t {
    RND_WAITING, RND_SENDING, RND_BETWEEN,                                 // active
    RND_DONE, RND_STOPPED, RND_FAILED, RND_CLEARED, RND_DROPPED, RND_CANCELLED, // history
};

struct RoundEntry {
    uint32_t node;
    uint8_t  state;
    uint32_t totalMask, doneMask, askedMask;   // bit per server channel slot
    int8_t   slot;                             // channel being asked for or sent; -1 none
    uint32_t reqId;                            // request waiting or being sent
    uint32_t nextId;                           // asked again while sending: waiting behind it
    int8_t   nextSlot;
    uint16_t packets, sent, failed;            // the request being sent
    uint16_t msgs, failedTotal;                // whole round
    bool     more;
    uint32_t startUnix, startUptime;           // startUnix 0 = clock unset
    uint32_t endUnix, endUptime, lastUptime;
};

constexpr int      REQUEST_HISTORY_CAP = 50;
constexpr int      REQUEST_ACTIVE_CAP  = 32;
constexpr int      REQUEST_NODE_CAP    = 32;
// Quiet this long between channels and the round is over. A node waits 60 s for
// a reply and re-asks once; it asks again 30 s after a reply with "more".
constexpr uint32_t ROUND_IDLE_SEC      = 120;

class RequestLog {
public:
    // allMask: the slots a node with unknown channels can ask for.
    void begin(uint32_t allMask) { _allMask = allMask; }
    // A node's DISCOVER: mask = the slots it shares with the server.
    void discovered(uint32_t node, uint32_t mask);
    // replaces: id of a waiting request this one takes the place of (0 = none).
    void queued(uint32_t id, uint32_t node, int slot, uint32_t replaces, uint32_t nowUnix, uint32_t nowUptime);
    void started(uint32_t id, int packets, int msgs, bool more, uint32_t nowUnix, uint32_t nowUptime);
    void packetSent(uint32_t id, bool ok, uint32_t nowUnix, uint32_t nowUptime);
    // Ends the round holding request id as `why` (RND_CLEARED, RND_DROPPED).
    void ended(uint32_t id, RoundState why, uint32_t nowUnix, uint32_t nowUptime);
    // Ends node's active round as RND_CANCELLED (cancelled from the web page).
    bool cancel(uint32_t node, uint32_t nowUnix, uint32_t nowUptime);
    // Ends rounds idle between channels for ROUND_IDLE_SEC.
    void tick(uint32_t nowUnix, uint32_t nowUptime);

    // Sending first, then the queue in line order, then rounds between channels.
    int activeCount() const { return _activeLen; }
    const RoundEntry &active(int i) const { return _active[i]; }
    // Newest first; returns the number copied.
    int copyHistory(RoundEntry *out, int max) const;

private:
    struct NodeMemo { uint32_t node, shared, lastAsked; };
    int  findReq(uint32_t id) const;
    int  findNode(uint32_t node) const;
    NodeMemo &memo(uint32_t node);
    void moveTo(int from, int to);
    void finish(int idx, RoundState why, uint32_t nowUnix, uint32_t nowUptime);

    uint32_t   _allMask = 0;
    RoundEntry _active[REQUEST_ACTIVE_CAP];
    int        _activeLen = 0;
    RoundEntry _hist[REQUEST_HISTORY_CAP];
    int        _histHead = 0, _histLen = 0;
    NodeMemo   _memo[REQUEST_NODE_CAP] = {};
    int        _memoLen = 0, _memoNext = 0;
};

const char *roundStateName(uint8_t state);

// One round as a JSON object. name may be null; slotNames[i] names slot i
// (nSlots of them). Returns the length (NUL-terminated), or 0 if out is too small.
size_t roundJson(const RoundEntry &e, const char *name, const char *const *slotNames, int nSlots, char *out,
                 size_t cap);
