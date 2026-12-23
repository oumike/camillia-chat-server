#include "node_export.h"
#include <stdio.h>
#include <string.h>
#include "messages_json.h"
#include "settings.h"

int nodeExportList(const NodeNames &names, const PeerKeys &keys, uint32_t nowMs, NodeExport *out, int max) {
    int n = 0;
    for (int i = 0; i < names.count() && n < max; i++) {
        uint32_t id, lastMs;
        const char *ln, *sn;
        names.at(i, id, lastMs, ln, sn);
        out[n++] = NodeExport{id, (nowMs - lastMs) / 1000, ln, sn, nullptr};
    }
    const int named = n;
    for (int i = 0; i < keys.count(); i++) {
        uint32_t id, lastMs;
        const uint8_t *key;
        keys.at(i, id, lastMs, key);
        const uint32_t age = (nowMs - lastMs) / 1000;
        int j = 0;
        while (j < named && out[j].id != id) j++;
        if (j < named) {
            out[j].key = key;
            if (age < out[j].ageSec) out[j].ageSec = age;
        } else if (n < max) {
            out[n++] = NodeExport{id, age, "", "", key};
        }
    }
    for (int i = 1; i < n; i++) {   // insertion sort: newest first
        NodeExport e = out[i];
        int j = i;
        for (; j > 0 && out[j - 1].ageSec > e.ageSec; j--) out[j] = out[j - 1];
        out[j] = e;
    }
    return n;
}

size_t nodeExportJson(const NodeExport &n, bool clockSet, uint32_t nowUnix, char *out, size_t cap) {
    if (!out || !cap) return 0;
    char heard[16] = "null";
    if (clockSet && n.ageSec <= nowUnix) snprintf(heard, sizeof heard, "%lu", (unsigned long)(nowUnix - n.ageSec));
    int w = snprintf(out, cap, "{\"id\":\"!%08lx\",\"lastHeardUnix\":%s,\"lastHeardAgoSec\":%lu,\"longName\":",
                     (unsigned long)n.id, heard, (unsigned long)n.ageSec);
    if (w < 0 || (size_t)w >= cap) return 0;
    size_t len = (size_t)w;
    if (!jsonAppendString(out, cap, len, n.longName ? n.longName : "")) return 0;
    if (len + 14 >= cap) return 0;
    memcpy(out + len, ",\"shortName\":", 13);
    len += 13;
    out[len] = 0;
    if (!jsonAppendString(out, cap, len, n.shortName ? n.shortName : "")) return 0;
    char key[64] = "null";
    if (n.key) {
        char b64[48];
        formatKeyBase64(n.key, 32, b64, sizeof b64);
        snprintf(key, sizeof key, "\"%s\"", b64);
    }
    w = snprintf(out + len, cap - len, ",\"publicKey\":%s}", key);
    if (w < 0 || (size_t)w >= cap - len) return 0;
    return len + (size_t)w;
}
