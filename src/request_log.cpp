#include "request_log.h"
#include <stdio.h>
#include <string.h>
#include "messages_json.h"

static uint32_t bit(int slot) { return slot >= 0 && slot < 32 ? 1UL << slot : 0; }

int RequestLog::findReq(uint32_t id) const {
    for (int i = 0; i < _activeLen; i++)
        if (_active[i].reqId == id || _active[i].nextId == id) return i;
    return -1;
}

int RequestLog::findNode(uint32_t node) const {
    for (int i = 0; i < _activeLen; i++)
        if (_active[i].node == node) return i;
    return -1;
}

RequestLog::NodeMemo &RequestLog::memo(uint32_t node) {
    for (int i = 0; i < _memoLen; i++)
        if (_memo[i].node == node) return _memo[i];
    NodeMemo &m = _memo[_memoNext];
    _memoNext = (_memoNext + 1) % REQUEST_NODE_CAP;
    if (_memoLen < REQUEST_NODE_CAP) _memoLen++;
    m = NodeMemo{node, 0, 0};
    return m;
}

void RequestLog::moveTo(int from, int to) {
    if (from == to) return;
    RoundEntry e = _active[from];
    if (from > to) memmove(_active + to + 1, _active + to, sizeof(RoundEntry) * (size_t)(from - to));
    else memmove(_active + from, _active + from + 1, sizeof(RoundEntry) * (size_t)(to - from));
    _active[to] = e;
}

void RequestLog::finish(int idx, RoundState why, uint32_t nowUnix, uint32_t nowUptime) {
    RoundEntry e = _active[idx];
    memmove(_active + idx, _active + idx + 1, sizeof(RoundEntry) * (size_t)(_activeLen - idx - 1));
    _activeLen--;
    if (why == RND_DONE) {
        e.totalMask = e.doneMask;              // what this node actually shares
        memo(e.node).lastAsked = e.askedMask;
    }
    e.state = why;
    e.slot = -1;
    e.endUnix = nowUnix;
    e.endUptime = nowUptime;
    _hist[_histHead] = e;
    _histHead = (_histHead + 1) % REQUEST_HISTORY_CAP;
    if (_histLen < REQUEST_HISTORY_CAP) _histLen++;
}

void RequestLog::discovered(uint32_t node, uint32_t mask) {
    memo(node).shared = mask;
    int i = findNode(node);
    if (i >= 0) _active[i].totalMask = mask | _active[i].askedMask;
}

void RequestLog::queued(uint32_t id, uint32_t node, int slot, uint32_t replaces, uint32_t nowUnix,
                        uint32_t nowUptime) {
    int i = findNode(node);
    if (i < 0) {
        if (_activeLen >= REQUEST_ACTIVE_CAP) finish(0, RND_STOPPED, nowUnix, nowUptime);
        const NodeMemo &m = memo(node);
        RoundEntry e{};
        e.node = node;
        e.totalMask = m.shared ? m.shared : m.lastAsked ? m.lastAsked : _allMask;
        e.startUnix = nowUnix;
        e.startUptime = nowUptime;
        e.slot = e.nextSlot = -1;
        _active[_activeLen++] = e;
        i = _activeLen - 1;
    }
    RoundEntry &e = _active[i];
    e.totalMask |= bit(slot);
    e.lastUptime = nowUptime;
    if (e.state == RND_SENDING) {              // asked again before the reply finished
        e.nextId = id;
        e.nextSlot = (int8_t)slot;
        return;
    }
    const bool wasWaiting = e.state == RND_WAITING && replaces && replaces == e.reqId;
    e.state = RND_WAITING;
    e.reqId = id;
    e.slot = (int8_t)slot;
    if (wasWaiting) return;                    // keeps its place in line, as the server does
    int pos = 0;                               // joins the line behind the last waiting round
    while (pos < _activeLen && (_active[pos].state == RND_SENDING || _active[pos].state == RND_WAITING) &&
           pos != i)
        pos++;
    if (pos < i) moveTo(i, pos);
}

void RequestLog::started(uint32_t id, int packets, int msgs, bool more, uint32_t nowUnix, uint32_t nowUptime) {
    int i = findReq(id);
    if (i < 0) return;
    RoundEntry &e = _active[i];
    if (e.nextId == id) {
        e.slot = e.nextSlot;
        e.nextId = 0;
    }
    e.reqId = id;
    e.state = RND_SENDING;
    e.packets = (uint16_t)(packets < 0 ? 0 : packets);
    e.sent = e.failed = 0;
    e.msgs += (uint16_t)(msgs < 0 ? 0 : msgs);
    e.more = more;
    e.lastUptime = nowUptime;
    moveTo(i, 0);
    if (!_active[0].packets) finish(0, RND_FAILED, nowUnix, nowUptime);
}

void RequestLog::packetSent(uint32_t id, bool ok, uint32_t nowUnix, uint32_t nowUptime) {
    int i = findReq(id);
    if (i < 0 || _active[i].state != RND_SENDING || _active[i].reqId != id) return;
    RoundEntry &e = _active[i];
    if (ok) e.sent++;
    else e.failed++;
    e.lastUptime = nowUptime;
    if (e.sent + e.failed < e.packets) return;
    e.failedTotal += e.failed;
    e.askedMask |= bit(e.slot);
    if (!e.failed && !e.more) e.doneMask |= bit(e.slot);
    if (e.totalMask && !(e.totalMask & ~e.doneMask)) {
        finish(i, RND_DONE, nowUnix, nowUptime);
        return;
    }
    if (e.nextId) {
        e.state = RND_WAITING;
        e.reqId = e.nextId;
        e.slot = e.nextSlot;
        e.nextId = 0;
    } else {
        e.state = RND_BETWEEN;
        e.slot = -1;
        moveTo(i, _activeLen - 1);
    }
}

void RequestLog::ended(uint32_t id, RoundState why, uint32_t nowUnix, uint32_t nowUptime) {
    int i = findReq(id);
    if (i >= 0) finish(i, why, nowUnix, nowUptime);
}

bool RequestLog::cancel(uint32_t node, uint32_t nowUnix, uint32_t nowUptime) {
    int i = findNode(node);
    if (i < 0) return false;
    finish(i, RND_CANCELLED, nowUnix, nowUptime);
    return true;
}

void RequestLog::tick(uint32_t nowUnix, uint32_t nowUptime) {
    for (int i = _activeLen - 1; i >= 0; i--) {
        const RoundEntry &e = _active[i];
        if (e.state != RND_BETWEEN || nowUptime - e.lastUptime < ROUND_IDLE_SEC) continue;
        RoundState why = e.askedMask && !(e.askedMask & ~e.doneMask) ? RND_DONE
                         : e.failedTotal                             ? RND_FAILED
                                                                     : RND_STOPPED;
        finish(i, why, nowUnix, nowUptime);
    }
}

int RequestLog::copyHistory(RoundEntry *out, int max) const {
    int n = max < _histLen ? max : _histLen;
    for (int i = 0; i < n; i++)
        out[i] = _hist[(_histHead - 1 - i + 2 * REQUEST_HISTORY_CAP) % REQUEST_HISTORY_CAP];
    return n > 0 ? n : 0;
}

const char *roundStateName(uint8_t state) {
    static const char *const kNames[] = {"waiting", "sending", "between", "done",
                                         "stopped", "failed",  "cleared", "dropped", "cancelled"};
    return state < sizeof kNames / sizeof kNames[0] ? kNames[state] : "?";
}

static int popcount(uint32_t v) {
    int n = 0;
    for (; v; v &= v - 1) n++;
    return n;
}

static bool append(char *out, size_t cap, size_t &len, const char *s) {
    size_t n = strlen(s);
    if (len + n >= cap) return false;
    memcpy(out + len, s, n + 1);
    len += n;
    return true;
}

size_t roundJson(const RoundEntry &e, const char *name, const char *const *slotNames, int nSlots, char *out,
                 size_t cap) {
    if (!out || !cap) return 0;
    int n = snprintf(out, cap,
                     "{\"nodeId\":\"!%08lx\",\"state\":\"%s\",\"startUnix\":%lu,\"startUptime\":%lu,"
                     "\"endUnix\":%lu,\"endUptime\":%lu,\"total\":%d,\"done\":%d,\"packets\":%u,\"sent\":%u,"
                     "\"failed\":%u,\"msgs\":%u,\"more\":%s,\"node\":",
                     (unsigned long)e.node, roundStateName(e.state), (unsigned long)e.startUnix,
                     (unsigned long)e.startUptime, (unsigned long)e.endUnix, (unsigned long)e.endUptime,
                     popcount(e.totalMask), popcount(e.doneMask & e.totalMask), (unsigned)e.packets,
                     (unsigned)e.sent, (unsigned)e.failedTotal, (unsigned)e.msgs, e.more ? "true" : "false");
    if (n < 0 || (size_t)n >= cap) return 0;
    size_t len = (size_t)n;
    auto slotName = [&](int s) { return s >= 0 && s < nSlots && slotNames[s] ? slotNames[s] : ""; };
    if (!jsonAppendString(out, cap, len, name ? name : "")) return 0;
    if (!append(out, cap, len, ",\"ch\":")) return 0;
    if (!jsonAppendString(out, cap, len, slotName(e.slot))) return 0;
    if (!append(out, cap, len, ",\"chans\":[")) return 0;
    bool first = true;
    for (int s = 0; s < 32; s++) {
        if (!(e.totalMask & bit(s))) continue;
        if (!append(out, cap, len, first ? "{\"n\":" : ",{\"n\":")) return 0;
        first = false;
        if (!jsonAppendString(out, cap, len, slotName(s))) return 0;
        if (!append(out, cap, len, (e.doneMask & bit(s)) ? ",\"d\":1}" : ",\"d\":0}")) return 0;
    }
    if (!append(out, cap, len, "]}")) return 0;
    return len;
}
