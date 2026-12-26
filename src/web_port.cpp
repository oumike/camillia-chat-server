#include "web_port.h"

bool webPortParse(const char *s, uint16_t &out) {
    if (!s || !*s) return false;
    uint32_t v = 0;
    for (const char *p = s; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        v = v * 10 + (uint32_t)(*p - '0');
        if (v > 65535) return false;
    }
    if (v == 0) return false;
    out = (uint16_t)v;
    return true;
}
