#include "port_prompt.h"
#include <stdio.h>
#include "web_port.h"

void PortPrompt::open(uint16_t current) {
    _len = snprintf(_text, sizeof _text, "%u", (unsigned)current);
    _open = true;
    _invalid = false;
}

PortPrompt::Result PortPrompt::key(char c, uint16_t &out) {
    if (!_open) return NONE;
    if (c == 0x1b) {
        _open = false;
        return CANCELLED;
    }
    if (c == '\r') {
        if (webPortParse(_text, out)) {
            _open = false;
            return SAVED;
        }
        _invalid = true;
        return NONE;
    }
    if (c == '\b') {
        if (_len > 0) _text[--_len] = '\0';
        _invalid = false;
    } else if (c >= '0' && c <= '9' && _len < (int)sizeof _text - 1) {
        _text[_len++] = c;
        _text[_len] = '\0';
        _invalid = false;
    }
    return NONE;
}
