# Global monitor — design

## Intent

camillia-mt 8.0.0 added Global, an internet-only Camillia chat on a fixed MQTT
broker. The chat server should keep a record of what is said there, the same
way it records its mesh channels, so it can be read from the server's web page
and screen. The server only listens. It never joins in: no messages, no
nodeinfo, no position, no replies of any kind go to Global, now or as a
follow-up.

## Goals

- A second, listen-only MQTT connection to Global's broker, with Global's
  root, channel name and key copied from camillia-mt (`src/global_channel.h`).
- Global text broadcasts are stored in their own slot. They are saved to flash
  like any channel, held to the same per-channel limit, and the sender filter
  applies to them.
- Nodeinfo heard on Global updates the server's name and key tables, so
  senders show by name.
- Global appears in the web page's Messages list (with Clear), in the Storage
  card and status JSON, and on the status screens.
- A "Monitor Global" switch, on by default. It sits in the web config's MQTT
  card and is exported and imported in the YAML backup as
  `mqtt.globalMonitor`.

## Non-goals

- Nothing is published to Global, ever.
- Global is never announced to nodes, served over LoRa, or used for DM
  commands. It is not a chat-server channel; nodes keep their own Global
  history.
- No CardputerZero or other UI work outside this repo.
- The `cfg` CLI (the web flasher's Customize) gets no Global key.

## Anti-goals

- Any packet leaving the server because of Global traffic.
- Broker host, user or password appearing in docs, the web page or the PR.

## Constraints

- Settings are appended only: `bool globalMonitor` after `senderFilter`, with
  NVS layout version 10. A version-9 blob loads with Global monitoring on.
- No change to the vendored `lib/camillia_mesh`.
- The plain heltec-v4 is the test board. It is built only, never flashed.

## Approaches

1. **Second PubSubClient in its own module (chosen).** `global_monitor.cpp`
   owns a connection to the fixed broker, subscribes to
   `<root>/2/e/Global/#` and decrypts with Global's key (AES-CTR through
   `encryptPayload`, which is symmetric). It mirrors `mqtt_ingest.cpp` and
   never calls `publish`.
2. **Reuse the configured MQTT connection.** Rejected: Global is on a
   different, fixed broker, and the configured one may be off or pointed at
   a community broker.
3. **Add Global as an ordinary configured channel.** Rejected: it would be
   announced and served over LoRa, and it would take one of the user's 20
   slots.

## Design

- The Global store sits at slot index `chanCount`, just after the configured
  channels, when monitoring is on. `monitoredSlots(s)` is `chanCount + 1`
  with monitoring on, `chanCount` with it off. `globalSlot(s)` is
  `chanCount` or `-1`. The store, display and persistence arrays grow to
  `CS_MAX_STORES = CS_MAX_CHANNELS + 1`. `CsServer` still gets only
  `chanCount`, so Global is never served.
- Its file is `/cs/ch<slot>` with a meta channel id from `"Global"` and its
  key, so moving the slot (a channel-count change) starts it fresh, as any
  slot whose channel changes does.
- An envelope is used only if its channel id is `Global`, it is encrypted
  (hash not 0, cipher not empty), and it decrypts and decodes as Data. The
  text it carries must be a broadcast. Counters for received and decrypted
  envelopes go in the status JSON as `global`.

## Left to the builder

- Web wording, and where the Global row goes on the screens.
- Log lines.
