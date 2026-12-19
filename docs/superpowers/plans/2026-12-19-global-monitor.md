# Global Monitor Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The chat server records camillia-mt's Global chat over a second, listen-only MQTT connection.

**Architecture:** A new `global_monitor.cpp` mirrors `mqtt_ingest.cpp` against the fixed Global broker. Global's store is one extra slot after the configured channels. It is shown and persisted like the others, but it is never passed to `CsServer`.

**Tech Stack:** Arduino/ESP32-S3, PlatformIO, PubSubClient, Unity (native env).

**Spec:** `docs/superpowers/specs/2026-12-19-global-monitor-design.md`

## Global Constraints

- Nothing is ever published to Global: `global_monitor.cpp` never calls `publish`.
- Settings are append-only: `bool globalMonitor` goes after `senderFilter`; the NVS version goes from 9 to 10; a v9 blob loads with `globalMonitor = true`.
- The broker host, user and password appear only in `src/global_channel.h`.
- `lib/camillia_mesh` is unchanged.
- Build `heltec-v4` only. Never flash.

## Review Focus

- A v9 settings blob (existing devices) must load with every field kept and Global monitoring on. Covered by `test_upgrade_v9_blob`.
- With 20 configured channels plus Global, nothing may index past the arrays. That is why `CS_MAX_STORES` is 21.
- With monitoring off, there is no Global store, no web option and no connection. Covered by `test_global_slot`.
- YAML from before this change has no `globalMonitor` key, and importing it keeps the default (on). Covered by the YAML test.
- An envelope on Global with a different channel id, PKI or an empty payload is dropped, never stored.

---

### Task 1: Settings field, slot helpers, YAML

**Files:** `src/settings.h`, `src/settings.cpp`, `src/settings_nvs.cpp`, `src/settings_yaml.cpp`, `src/channel_store.h`, `test/test_settings/test_main.cpp`, `test/test_settings_yaml/test_main.cpp`

**Interfaces (produces):**
- `Settings::globalMonitor` (bool).
- `int monitoredSlots(const Settings &s)`, which is `chanCount + (globalMonitor ? 1 : 0)`.
- `int globalSlot(const Settings &s)`, which is `globalMonitor ? chanCount : -1`.
- `constexpr int CS_MAX_STORES = CS_MAX_CHANNELS + 1`.
- `SETTINGS_V9_END` and `SETTINGS_V9_BLOB_LEN`.

- [ ] Write the tests:
  - `test_upgrade_v9_blob`: a v9 blob keeps `senderFilter`, gets `globalMonitor == true`, and `ver 9` with `sizeof(Settings)` is rejected unless it equals the v9 length.
  - `test_global_slot`: on with 3 channels gives slots 4 and global slot 3; off gives 3 and -1.
  - `test_defaults`: asserts `globalMonitor` is true.
  - The YAML round trip keeps `globalMonitor: false`, and a YAML without the key keeps the default.
- [ ] Run `pio test -e native -f test_settings -f test_settings_yaml`. Expected: the build fails because `globalMonitor` does not exist yet.
- [ ] Implement:
  - The default is true.
  - `settingsFromBlob` gets a v10 branch for the current layout, and v9 becomes a prefix copy.
  - `kSettingsVersion` becomes 10.
  - YAML key `globalMonitor` in the `mqtt:` section.
- [ ] Run the tests again. Expected: they pass.
- [ ] Commit.

### Task 2: Global monitor connection and storage wiring

**Files:**
- Create: `src/global_channel.h`, `src/global_monitor.h`, `src/global_monitor.cpp`
- Modify: `src/main.cpp`, `src/persistence.cpp`, `src/persistence.h`, `src/status_display.h`, `src/status_display_lvgl.cpp`, `src/channel_store.cpp`, `src/boards/tdeck_pro/status_display_epaper.cpp`, `src/web_ui.cpp`

**Interfaces:**
- `void globalBegin(const Settings &s, uint32_t myNodeId, std::function<void(const MeshPacket &)> onPacket)`
- `void globalLoop(uint32_t nowMs)`
- `const char *globalState()`
- `void globalCounters(uint32_t &received, uint32_t &decrypted)`
- `gch::kHost`, `kPort`, `kUser`, `kPass`, `kRoot`, `kChannelName`, `kPsk[32]`, copied verbatim from camillia-mt.

Steps:

- [ ] Size every per-store array with `CS_MAX_STORES`:
  - `s_stores`
  - `s_lastSaveMs`
  - `DisplayStatus::chanCounts`
  - the LVGL `order[]`
  - `newestAcross`'s heads, its live array and its clamp
  - the e-paper `chans`
- [ ] Persistence:
  - `persistLoadAll` also loads the Global slot, with id `csp::channelId("Global", kPsk, 32)`.
  - `persistFits` counts the extra ring when monitoring is on.
- [ ] Global monitor:
  - Subscribe to `<kRoot>/2/e/Global/#`.
  - Drop an envelope unless its channel id is `Global`, its hash is not 0 and its cipher is not empty.
  - Decrypt with `encryptPayload(hdr.id, hdr.from, kPsk, 32, ...)`, then `decodeData`.
  - Set `chanIdx = -1` and pass the packet to main.
- [ ] Main:
  - Add `ingestGlobal(pkt)`. Nodeinfo updates names and keys with no answer. A broadcast text is stored, if the sender filter allows it, in `s_stores[globalSlot]` as `SRC_MQTT`.
  - Status, storage, list, clear, display and save loops use `monitoredSlots`.
  - The slot name is "Global".
  - The status JSON gets `"global":{"state","received","decrypted"}`.
- [ ] Web:
  - The MQTT card gets a "Monitor Global" toggle `globalOn`, and the save handler reads it.
  - The Messages select gets a "Global" option when monitoring is on.
  - The `handleMessages` and `handleClear` bounds use `monitoredSlots`.
  - The overview gets a Global stat.
- [ ] Run `pio test -e native`. Expected: all pass.
- [ ] Run `pio run -e heltec-v4`. Expected: SUCCESS.
- [ ] Check `grep -n publish src/global_monitor.cpp`. Expected: no matches.
- [ ] Commit.

### Task 3: README

- [ ] Add a "Global" paragraph: listen only, the toggle, where the messages show, never served over LoRa. No broker details.
- [ ] Commit.
