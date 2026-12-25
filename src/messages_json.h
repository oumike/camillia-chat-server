#pragma once
// JSON for the web "Messages" tab. Pure C++, no Arduino.
#include <stddef.h>
#include <stdint.h>
#include "channel_store.h"

// One stored message as a JSON object. ageSec 0xFFFFFFFF is written as null.
// name, when non-empty, is the sender's known node name, written as "name".
// Returns the length written (NUL-terminated), or 0 if out is too small.
size_t messageJson(const StoredMsg &m, uint32_t ageSec, char *out, size_t cap,
                   const char *name = nullptr);

// Appends s as a quoted, escaped JSON string at out[n], advancing n and keeping
// out NUL-terminated. False (out unchanged past the old n) if cap is too small.
bool jsonAppendString(char *out, size_t cap, size_t &n, const char *s);
