#pragma once
// REQUESTs being served and the last REQUEST_HISTORY_CAP finished ones, for the
// web System Monitor. Fed from CsServer's onRequest events plus each packet's
// send result; times come from the caller. RAM only. Pure C++, no Arduino.
#include <stddef.h>
#include <stdint.h>

enum ReqState : uint8_t {
    REQ_WAITING, REQ_SENDING,                               // active
    REQ_DONE, REQ_FAILED, REQ_REPLACED, REQ_CLEARED, REQ_DROPPED,   // history
};

struct RequestEntry {
    uint32_t id, node;
    int8_t   slot;
    uint8_t  state;
    uint32_t rxUnix, rxUptime;     // rxUnix 0 = clock unset
    uint32_t endUnix, endUptime;   // history only
    uint16_t packets, sent, failed, msgs;
    bool     more;
};

constexpr int REQUEST_HISTORY_CAP = 50;
constexpr int REQUEST_ACTIVE_CAP  = 32;

class RequestLog {
public:
    // replaces: id of a waiting request this one takes the place of (0 = none).
    void queued(uint32_t id, uint32_t node, int slot, uint32_t replaces, uint32_t nowUnix, uint32_t nowUptime);
    void started(uint32_t id, int packets, int msgs, bool more, uint32_t nowUnix, uint32_t nowUptime);
    void packetSent(uint32_t id, bool ok, uint32_t nowUnix, uint32_t nowUptime);
    // Moves an active request to history as `why` (REQ_CLEARED, REQ_DROPPED, ...).
    void ended(uint32_t id, ReqState why, uint32_t nowUnix, uint32_t nowUptime);

    // In serving order: the one sending first, then the queue.
    int activeCount() const { return _activeLen; }
    const RequestEntry &active(int i) const { return _active[i]; }
    // Newest first; returns the number copied.
    int copyHistory(RequestEntry *out, int max) const;

private:
    int  find(uint32_t id) const;
    void finish(int idx, ReqState why, uint32_t nowUnix, uint32_t nowUptime);

    RequestEntry _active[REQUEST_ACTIVE_CAP];
    int _activeLen = 0;
    RequestEntry _hist[REQUEST_HISTORY_CAP];
    int _histHead = 0, _histLen = 0;
};

const char *reqStateName(uint8_t state);

// One entry as a JSON object. name/chan may be null. Returns the length
// (NUL-terminated), or 0 if out is too small.
size_t requestJson(const RequestEntry &e, const char *name, const char *chan, char *out, size_t cap);
