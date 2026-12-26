#pragma once
// CardputerZero keyboard for the status pages: the tca8418 keypad's evdev
// device (or $CS_KBD), read without blocking. Only the keys the status pages
// use are reported.
#include <stdint.h>

enum CzKey : uint8_t { CZ_NONE, CZ_NEXT, CZ_PREV, CZ_ESC, CZ_ENTER, CZ_BACKSPACE, CZ_DIGIT, CZ_P };

struct CzKeyEvent {
    CzKey key = CZ_NONE;
    char  digit = 0;   // '0'-'9' for CZ_DIGIT
};

// Next key press, if one is waiting. Opens the keypad on first use and looks
// for it again every few seconds while it is missing.
bool czeroTakeKey(CzKeyEvent &k);

// Whether Esc is held down now, as of the events czeroTakeKey has read.
bool czeroEscDown();
