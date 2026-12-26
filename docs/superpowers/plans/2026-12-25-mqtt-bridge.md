# MQTT Bridge Mode Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add an optional MQTT bridge mode to the chat server. Packets heard over LoRa on monitored channels, and private DMs, are published to the broker still encrypted. Packets from the broker are retransmitted over LoRa.

**Architecture:**
- A pure module, `src/bridge_rules.{h,cpp}`, makes every bridge decision: duplicate/heard sets, ok_to_mqtt, uplink/downlink verdicts, header rewrite, and topics. It is unit tested natively.
- `radio_link` gains a hook that sees every heard frame and a raw-frame transmit.
- `mqtt_ingest` gains publishing, the PKI subscription and a downlink callback.
- `main.cpp` wires them together and applies the airtime cap.

**Tech Stack:** C++17, Arduino/ESP32, PubSubClient, PlatformIO, Unity native tests.

**Spec:** `docs/superpowers/specs/2026-12-24-mqtt-bridge-design.md`

## Global Constraints

- **Setting:** `Settings.mqttBridge` (bool) is appended after `globalMonitor`. The NVS version goes 10 → 11, and v10 blobs load with the bridge off.
- **Validation:** the bridge on with MQTT off fails with exactly `MQTT bridge needs MQTT enabled`.
- **Uplink topics:** `<root>/2/e/<channel name>/!<8 hex id>` for channels and `<root>/2/e/PKI/!<8 hex id>` for PKI. Lowercase hex, zero-padded.
- **PKI subscription:** `<root>/2/e/PKI/#`, only while the bridge is on.
- **Via-MQTT flag:** `MeshHdr.flags & 0x10`. The hop limit is `flags & 0x07` and hop_start is `(flags >> 5) & 0x07`.
- **Downlink rewrite:** the hop limit is capped at 3, hop_start is unchanged, and the via-MQTT flag is set.
- **Seen-set:** 256 (from, id) entries. The LoRa-heard node set holds 256 node ids.
- **Airtime cap:** downlinks only while used airtime plus this packet stays at or under min(10, region duty) percent.
- **Never bridged:** the discovery channel (slot -1), Global, and packets from this server.
- **Uplink size:** a PKI uplink requires rawLen > 12.

## Review Focus

1. **Broker echo of our own uplink.** A packet we published comes straight back on our subscription. It must not be transmitted. It is caught by the topic gateway check and by the seen-set, and is tested in Task 2.
2. **The same LoRa packet heard several times** as different nodes relay it. It must be uplinked once, and is tested in Task 2 through the seen-set.
3. **A packet from another gateway** whose via-MQTT flag is set when we hear it over LoRa. It must not be uplinked. Tested in Task 2.
4. **A Data message with no bitfield** (pre-2.3 senders). It must still be uplinked: absent means allowed. Tested in Task 2.
5. **A v10 settings blob** from a server updated over OTA. It must load intact with the bridge off. Tested in Task 1.

---

### Task 1: The bridge setting

**Files:**
- Modify:
  - `src/settings.h`
  - `src/settings.cpp`
  - `src/settings_nvs.cpp`
  - `src/settings_yaml.cpp`
  - `src/cfg_cli.cpp`
  - `src/web_ui.cpp`
- Test:
  - `test/test_settings/test_main.cpp`
  - `test/test_settings_yaml/test_main.cpp`
  - `test/test_cfg_cli/test_main.cpp`

**Interfaces:**
- Produces: `bool Settings::mqttBridge`; `SETTINGS_V10_END`; `SETTINGS_V10_BLOB_LEN`.

- [ ] **Step 1: Write the failing tests.**
  - `test_defaults_bridge_off`: after `settingsDefaults`, `mqttBridge` is false.
  - `test_v10_blob_upgrades_bridge_off`: write a v10 blob of `SETTINGS_V10_BLOB_LEN` bytes from a Settings whose `globalMonitor` is false. It loads with `globalMonitor` false and `mqttBridge` false. A blob one byte short is rejected.
  - `test_validate_bridge_needs_mqtt`: bridge on with MQTT off fails, and the error contains `MQTT bridge needs MQTT enabled`. With MQTT on and a host set, it passes.
  - YAML `test_yaml_bridge_round_trip`: the `mqtt:` section emits `bridge: true` and parses it back. `bridge: maybe` is rejected.
  - cfg_cli `test_set_mqtt_bridge`:
    - `cfg set mqtt host=h root=r bridge=1` stages `mqttBridge` true.
    - Without `bridge=`, the staged value is unchanged.
    - `bridge=2` fails with `[cfg] err mqtt: bad bridge`.
- [ ] **Step 2: Run the tests and confirm they fail.**
  Run `pio test -e native -f test_settings -f test_settings_yaml -f test_cfg_cli`. Expected: compile errors or failures about `mqttBridge`.
- [ ] **Step 3: Implement.**
  - Append the field and set its default to false.
  - In `settingsFromBlob`, version 11 is the full struct, and version 10 copies up to `SETTINGS_V10_END` over the defaults. Update the header comment.
  - Set `kSettingsVersion = 11` and add the validation.
  - YAML key `bridge` goes under `mqtt:`, after `globalMonitor`.
  - cfg_cli: optional key `bridge=0|1` in `setMqtt`, documented in its usage comment.
  - Web UI: a toggle "MQTT bridge" (`mqttBridge`) on the MQTT card, after Topic root. Hint: "Relay this mesh to and from the broker (needs MQTT on)". It is saved in the handler next to `globalOn`.
- [ ] **Step 4: Run the tests and confirm they pass.**
  Run the same command. Expected: all PASS.
- [ ] **Step 5: Commit.**
  Message: "settings: MQTT bridge setting (NVS v11)".

### Task 2: Bridge rules (pure)

**Files:**
- Create:
  - `src/bridge_rules.h`
  - `src/bridge_rules.cpp`
  - `test/test_bridge_rules/test_main.cpp`
- Modify: `platformio.ini`. Add `+<bridge_rules.cpp>` to `[env:native] build_src_filter`.

**Interfaces:**
- Consumes: `MeshHdr` from `mesh_proto.h`. On native builds `camillia_mesh` is ignored, so `bridge_rules.h` declares its own minimal `BridgeHdr { uint32_t to, from, id; uint8_t flags, channel; }`. Device code converts to and from `MeshHdr`.
- Produces:
  - `class RecentSet { explicit RecentSet(); bool contains(uint64_t k) const; void add(uint64_t k); }`
    - Fixed capacity 256, a ring that overwrites the oldest.
    - `add` of a key already present is a no-op.
  - `inline uint64_t packetKey(uint32_t from, uint32_t id)` → `(uint64_t)from << 32 | id`.
  - `bool dataOkToMqtt(const uint8_t *data, size_t len)`
    - Walks the Data protobuf's top-level fields.
    - Returns false only when field 9 (varint) is present with bit 0 clear.
    - Absent or malformed → true.
  - `enum class Uplink { None, Channel, Pki };`
  - `Uplink uplinkKind(const BridgeHdr &h, int slot, size_t rawLen, uint32_t myId, bool okToMqtt)`
    - None when: `h.from == myId`, the via-MQTT flag is set, or `!okToMqtt`.
    - Channel when `slot >= 0`.
    - Pki when `h.channel == 0 && rawLen > 12`.
    - Otherwise None.
  - `void bridgeTopic(const char *root, const char *chan, uint32_t nodeId, char *out, size_t cap)`
    - Produces `root/2/e/chan/!%08x`.
  - `uint32_t topicGateway(const char *topic)`
    - Parses a final `/!xxxxxxxx` segment, returning 0 when absent or malformed.
  - `enum class Downlink { Send, Echo, Duplicate, NotMonitored, NotLocal };`
  - `Downlink downlinkVerdict(const BridgeHdr &h, bool isPki, uint32_t topicGw, uint32_t myId, bool chanMonitored, bool destHeard, bool seen)`
    - Checked in this order:
      1. Echo if `topicGw == myId || h.from == myId`.
      2. Duplicate if seen.
      3. For PKI: NotLocal if `!destHeard`.
      4. Otherwise NotMonitored if `!chanMonitored`.
      5. Send.
  - `uint8_t downlinkFlags(uint8_t flags)`
    - Hop limit `min(limit, 3)`, hop_start kept, via-MQTT (0x10) set, other bits kept.

- [ ] **Step 1: Write the failing tests.**
  - RecentSet:
    - Contains what was added.
    - After 257 distinct adds, the first is gone and the 257th is present.
  - dataOkToMqtt:
    - `{08 01 12 01 41}` (no bitfield) → true.
    - `... 48 00` → false.
    - `... 48 01` → true.
    - Truncated varint → true.
  - uplinkKind:
    - Our own `from` → None.
    - `flags 0x10` → None.
    - okToMqtt false → None.
    - slot 2 → Channel.
    - slot -1 on a non-zero channel → None (discovery).
    - Channel 0 with rawLen 13 → Pki.
    - Channel 0 with rawLen 12 → None.
    - Echo case: a LoRa packet's key added to RecentSet, then the same key on downlink with `seen=true`, gives Duplicate.
  - bridgeTopic: `("msh/US","LongFast",0xab) == "msh/US/2/e/LongFast/!000000ab"`.
  - topicGateway:
    - `"msh/US/2/e/LongFast/!a1b2c3d4"` → `0xa1b2c3d4`.
    - `".../LongFast"` → 0.
    - `"!zz"` → 0.
  - downlinkVerdict covers each branch, including that Echo beats Duplicate.
  - downlinkFlags:
    - `0xE7` (start 7, limit 7) → `0xF3`.
    - `0x62` (start 3, limit 2) → `0x72`.
- [ ] **Step 2: Run the tests and confirm they fail.**
  Run `pio test -e native -f test_bridge_rules`. Expected: compile error, `bridge_rules.h` not found.
- [ ] **Step 3: Implement `src/bridge_rules.{h,cpp}`** with the signatures above, in pure C++ with no Arduino.
- [ ] **Step 4: Run all the native tests and confirm they pass.**
  Run `pio test -e native`. Expected: all suites PASS.
- [ ] **Step 5: Commit.**
  Message: "bridge: pure uplink/downlink rules".

### Task 3: Device wiring, status and README

**Files:**
- Modify:
  - `src/radio_link.{h,cpp}`
  - `src/mqtt_ingest.{h,cpp}`
  - `src/main.cpp`
  - `src/web_ui.cpp`
  - `README.md`
- No native test: this is glue around tested rules and the radio/MQTT drivers. It is verified by building.

**Interfaces:**
- Consumes: everything Task 2 produces; `Settings::mqttBridge`.
- Produces:
  - In `radio_link`:
    - `using HeardFn = void (*)(const MeshPacket &pkt);`
    - `void radioSetHeard(HeardFn fn);`, called for every frame `Radio.pollRx` returns, before the decrypted/PKI filter.
    - `bool radioSendRaw(const MeshHdr &hdr, const uint8_t *cipher, size_t len);`, which sends the header and ciphertext unchanged.
    - `int slotForHash(uint8_t hash);`, which gives the store slot 0..chanCount-1 whose key hash matches, or -2.
  - In `mqtt_ingest`:
    - `bool mqttPublishEnvelope(const MeshHdr &hdr, const uint8_t *cipher, size_t len, float snr, int32_t rssi, const char *chanName);`
      - A no-op returning false unless the bridge is on and connected.
      - Topic via `bridgeTopic`, payload via `encodeServiceEnvelope` with `gateway_id "!%08x"`. `rx_time` is `time(nullptr)` once the clock is valid, else 0.
    - `using DownlinkFn = void (*)(const MeshHdr &hdr, const uint8_t *cipher, size_t len, const char *chanName, uint32_t topicGw);`
    - `void mqttSetDownlink(DownlinkFn fn);`, called from `onMessage` for every decoded envelope when the bridge is on, before the existing PKI/decrypt handling. That handling is unchanged.
    - `connect()` also subscribes to `<root>/2/e/PKI/#` when the bridge is on.

- [ ] **Step 1: radio_link.** Add the hook, `radioSendRaw` and `slotForHash`.
- [ ] **Step 2: mqtt_ingest.** Add the publish, the PKI subscription and the downlink callback. Update the header comment ("This module never publishes" → describe bridge mode).
- [ ] **Step 3: main.cpp.**
  - **Static state:** `RecentSet s_seen, s_loraNodes`; counters `s_bridgeUp, s_bridgeDown, s_bridgeDup, s_bridgeAirtime`.
  - **Heard hook:**
    - Add `from` to `s_loraNodes`.
    - Compute `slot = slotForPacket(pkt)` for decrypted packets, else -2.
    - When slot ≥ 0, get `okToMqtt` by re-running `decryptPacket` on `rawCipher` and calling `dataOkToMqtt`.
    - Call `uplinkKind`.
    - If the key is not in `s_seen` and the kind is not None, publish (channel name `s_settings.ch[slot].name`, or "PKI") and count it.
    - Always add the key to `s_seen`.
  - **Downlink callback:**
    - Build the verdict:
      - `isPki = !strcmp(chanName, "PKI")`
      - `chanMonitored = slotForHash(hdr.channel) >= 0`
      - `destHeard = s_loraNodes.contains(hdr.to)`
      - `seen = s_seen.contains(key)`
    - Count Duplicate.
    - On Send:
      - Rewrite the flags with `downlinkFlags`.
      - Check `s_airtime.canSend(now, airMsFor(16 + len), min<uint8_t>(10, s_dutyLimitPct))`. Count and drop if not.
      - Otherwise call `radioSendRaw`, record the airtime, add to `s_seen` and count it.
  - **Registration:** register both in `setup()` only when `s_settings.mqttBridge`.
- [ ] **Step 4: Status.**
  - `statusJson` adds `"bridge":{"on":bool,"up":N,"down":N,"dup":N,"airtime":N}`.
  - The web status page shows a "Bridge" stat when it is on: "N up · N down · N dropped (airtime)".
- [ ] **Step 5: README.** Replace the "never publishes" text with a short "MQTT bridge" section covering:
  - what is bridged
  - the topics
  - the loop and airtime safeguards
  - that it needs MQTT on
- [ ] **Step 6: Build and test.**
  - Run `pio run -e heltec-v4 -e heltec-v4-expansion` and `pio test -e native`.
  - Expected: both builds SUCCESS, all tests PASS.
- [ ] **Step 7: Commit.**
  Message: "bridge: publish LoRa traffic and relay broker packets".
