#pragma once
// The web config's "Export nodes (JSON)": every node in the names table or the
// public-key table, most recently heard first. Pure C++, no Arduino.
#include <stddef.h>
#include <stdint.h>
#include "node_names.h"
#include "peer_keys.h"

struct NodeExport {
    uint32_t       id;
    uint32_t       ageSec;      // since last heard, by either table
    const char    *longName;    // "" if unknown
    const char    *shortName;   // "" if unknown
    const uint8_t *key;         // nullptr if unknown
};

constexpr int NODE_EXPORT_CAP = NODE_NAMES_CAP + PEER_KEYS_CAP;

// Merges both tables into out (newest first); returns the count. Pointers are
// valid until either table is next updated.
int nodeExportList(const NodeNames &names, const PeerKeys &keys, uint32_t nowMs, NodeExport *out, int max);

// One node as a JSON object. lastHeardUnix is null when clockSet is false.
// Returns the length (NUL-terminated), or 0 if out is too small.
size_t nodeExportJson(const NodeExport &n, bool clockSet, uint32_t nowUnix, char *out, size_t cap);
