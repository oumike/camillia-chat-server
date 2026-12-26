#pragma once
// Esc on the CardputerZero, as in camillia-mt: a quick tap is Esc; held for
// three seconds it quits to the launcher, with a countdown shown after the
// first half second. Releasing once the countdown shows cancels: neither Esc
// nor quit. Pure C++, no Arduino.
#include <stdint.h>

class EscHold {
public:
    enum Event { NONE, TAP, QUIT };
    static constexpr uint32_t kQuitHoldMs = 3000;
    static constexpr uint32_t kCountdownDelayMs = 500;

    void  press(uint32_t nowMs);                // Esc went down (repeats while held are ignored)
    Event update(uint32_t nowMs, bool escDown); // call every loop with the key's current state
    bool  active() const { return _pending; }
    bool  countdownVisible(uint32_t nowMs) const;
    int   secondsLeft(uint32_t nowMs) const;    // 3, 2, 1 while held

private:
    bool     _pending = false;
    uint32_t _since = 0;
};
