#pragma once
// The CardputerZero's on-screen web-port editor (P on the status pages): the
// current port as text, edited with digits and Backspace. Enter saves a valid
// port (web_port.h rules), Esc cancels. Pure C++, no Arduino.
#include <stdint.h>

class PortPrompt {
public:
    enum Result { NONE, SAVED, CANCELLED };

    void open(uint16_t current);
    bool isOpen() const { return _open; }
    // '0'-'9', '\b' (Backspace), '\r' (Enter), 0x1b (Esc); anything else is ignored.
    // SAVED puts the port in `out`; an invalid port stays open with invalid() set.
    Result key(char c, uint16_t &out);
    const char *text() const { return _text; }
    bool invalid() const { return _invalid; }

private:
    bool _open = false;
    bool _invalid = false;
    char _text[6] = "";
    int  _len = 0;
};
