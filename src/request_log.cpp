#include "request_log.h"
#include <stdio.h>
#include <string.h>
#include "messages_json.h"

int RequestLog::find(uint32_t id) const {
    for (int i = 0; i < _activeLen; i++)
        if (_active[i].id == id) return i;
    return -1;
}

void RequestLog::finish(int idx, ReqState why, uint32_t nowUnix, uint32_t nowUptime) {
    RequestEntry e = _active[idx];
    memmove(_active + idx, _active + idx + 1, sizeof(RequestEntry) * (size_t)(_activeLen - idx - 1));
    _activeLen--;
    e.state = why;
    e.endUnix = nowUnix;
    e.endUptime = nowUptime;
    _hist[_histHead] = e;
    _histHead = (_histHead + 1) % REQUEST_HISTORY_CAP;
    if (_histLen < REQUEST_HISTORY_CAP) _histLen++;
}

void RequestLog::queued(uint32_t id, uint32_t node, int slot, uint32_t replaces, uint32_t nowUnix,
                        uint32_t nowUptime) {
    RequestEntry e{};
    e.id = id;
    e.node = node;
    e.slot = (int8_t)slot;
    e.state = REQ_WAITING;
    e.rxUnix = nowUnix;
    e.rxUptime = nowUptime;
    int old = replaces ? find(replaces) : -1;
    if (old >= 0) {
        // Keep its place in line, as the server does.
        RequestEntry prev = _active[old];
        prev.state = REQ_REPLACED;
        prev.endUnix = nowUnix;
        prev.endUptime = nowUptime;
        _active[old] = e;
        _hist[_histHead] = prev;
        _histHead = (_histHead + 1) % REQUEST_HISTORY_CAP;
        if (_histLen < REQUEST_HISTORY_CAP) _histLen++;
        return;
    }
    if (_activeLen >= REQUEST_ACTIVE_CAP) finish(0, REQ_DROPPED, nowUnix, nowUptime);
    _active[_activeLen++] = e;
}

void RequestLog::started(uint32_t id, int packets, int msgs, bool more, uint32_t nowUnix, uint32_t nowUptime) {
    int i = find(id);
    if (i < 0) return;
    RequestEntry e = _active[i];
    memmove(_active + 1, _active, sizeof(RequestEntry) * (size_t)i);   // to the front
    e.state = REQ_SENDING;
    e.packets = (uint16_t)(packets < 0 ? 0 : packets);
    e.msgs = (uint16_t)(msgs < 0 ? 0 : msgs);
    e.more = more;
    _active[0] = e;
    if (!e.packets) finish(0, REQ_FAILED, nowUnix, nowUptime);
}

void RequestLog::packetSent(uint32_t id, bool ok, uint32_t nowUnix, uint32_t nowUptime) {
    int i = find(id);
    if (i < 0 || _active[i].state != REQ_SENDING) return;
    RequestEntry &e = _active[i];
    if (ok) e.sent++;
    else e.failed++;
    if (e.sent + e.failed >= e.packets) finish(i, e.failed ? REQ_FAILED : REQ_DONE, nowUnix, nowUptime);
}

void RequestLog::ended(uint32_t id, ReqState why, uint32_t nowUnix, uint32_t nowUptime) {
    int i = find(id);
    if (i >= 0) finish(i, why, nowUnix, nowUptime);
}

int RequestLog::copyHistory(RequestEntry *out, int max) const {
    int n = max < _histLen ? max : _histLen;
    for (int i = 0; i < n; i++)
        out[i] = _hist[(_histHead - 1 - i + 2 * REQUEST_HISTORY_CAP) % REQUEST_HISTORY_CAP];
    return n > 0 ? n : 0;
}

const char *reqStateName(uint8_t state) {
    static const char *const kNames[] = {"waiting", "sending", "done", "failed", "replaced", "cleared", "dropped"};
    return state < sizeof kNames / sizeof kNames[0] ? kNames[state] : "?";
}

size_t requestJson(const RequestEntry &e, const char *name, const char *chan, char *out, size_t cap) {
    if (!out || !cap) return 0;
    int n = snprintf(out, cap,
                     "{\"id\":%lu,\"nodeId\":\"!%08lx\",\"state\":\"%s\",\"rxUnix\":%lu,\"rxUptime\":%lu,"
                     "\"endUnix\":%lu,\"endUptime\":%lu,\"packets\":%u,\"sent\":%u,\"failed\":%u,"
                     "\"msgs\":%u,\"more\":%s,\"node\":",
                     (unsigned long)e.id, (unsigned long)e.node, reqStateName(e.state), (unsigned long)e.rxUnix,
                     (unsigned long)e.rxUptime, (unsigned long)e.endUnix, (unsigned long)e.endUptime,
                     (unsigned)e.packets, (unsigned)e.sent, (unsigned)e.failed, (unsigned)e.msgs,
                     e.more ? "true" : "false");
    if (n < 0 || (size_t)n >= cap) return 0;
    size_t len = (size_t)n;
    if (!jsonAppendString(out, cap, len, name ? name : "")) return 0;
    if (len + 8 >= cap) return 0;
    memcpy(out + len, ",\"ch\":", 6);
    len += 6;
    if (!jsonAppendString(out, cap, len, chan ? chan : "")) return 0;
    if (len + 2 > cap) return 0;
    out[len++] = '}';
    out[len] = 0;
    return len;
}
