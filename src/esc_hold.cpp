#include "esc_hold.h"

void EscHold::press(uint32_t nowMs) {
    if (_pending) return;
    _pending = true;
    _since = nowMs;
}

EscHold::Event EscHold::update(uint32_t nowMs, bool escDown) {
    if (!_pending) return NONE;
    const uint32_t held = nowMs - _since;
    if (!escDown) {
        _pending = false;
        return held < kCountdownDelayMs ? TAP : NONE;
    }
    if (held >= kQuitHoldMs) {
        _pending = false;
        return QUIT;
    }
    return NONE;
}

bool EscHold::countdownVisible(uint32_t nowMs) const {
    return _pending && nowMs - _since >= kCountdownDelayMs;
}

int EscHold::secondsLeft(uint32_t nowMs) const {
    const uint32_t held = nowMs - _since;
    const uint32_t left = held >= kQuitHoldMs ? 0 : kQuitHoldMs - held;
    return (int)((left + 999) / 1000);
}
