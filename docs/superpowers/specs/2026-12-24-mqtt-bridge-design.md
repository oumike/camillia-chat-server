# MQTT bridge mode — design

## Intent

Meshtastic firmware can act as an MQTT gateway: one radio on the internet links
the LoRa mesh it hears to a broker. The owner has run that setup with a
dedicated node. This adds the same job to the chat server as an option, so one
box both stores messages and bridges the mesh, using the MQTT broker it is
already configured for.

## Goals

- A **MQTT bridge** setting, off by default. It is only allowed while MQTT is on,
  and it uses the existing broker settings (host, port, user, password, root).
- **Uplink:** every packet heard over LoRa on a monitored channel is published to
  the broker as a Meshtastic ServiceEnvelope, of every port type and still
  encrypted, at `<root>/2/e/<channel name>/!<server id>`.
- **PKI uplink:** PKI DMs heard over LoRa (header channel hash 0) are published
  to `<root>/2/e/PKI/!<server id>`.
- **Downlink:** packets arriving from the broker on a monitored channel, or on
  PKI, are retransmitted over LoRa.
- Storage is unchanged. A text message is stored once, whichever way it arrived.

## Non-goals

- Bridging channels the server does not monitor. Their names are unknown, so
  there is no topic to use.
- JSON or decoded ("/2/json", "/2/c") topics, and map reports.
- Any change to camillia-mt.

## Anti-goals

- A loop: MQTT → RF → MQTT, or a packet echoed back to its origin.
- Flooding the air from a busy broker.
- Uplinking a packet whose sender opted out of MQTT.

## Rules

### Uplink (LoRa → broker)

A packet heard over LoRa is published when all of these hold:

- Bridge mode is on and the broker is connected.
- It decrypted with a monitored channel's key, with a matching header hash.
  Otherwise it is a PKI packet (hash 0) longer than 12 bytes.
- It is not from this server.
- The header's via-MQTT flag (`flags & 0x10`) is clear, meaning another gateway
  did not just put it on the air.
- For channel packets: Data.bitfield bit 0 (ok_to_mqtt) is set. A PKI packet
  cannot be read, so it is uplinked as upstream does.
- It has not already been published, using the seen-set below.

Packets on the camillia-cs discovery channel and on Global are never bridged.
*My call:* discovery is the server's own protocol, not user traffic, and Global
is already internet-only.

The envelope carries the original header and the ciphertext exactly as heard,
plus rx_snr, rx_rssi and rx_time, using the existing
`encodeServiceEnvelope()`. `channel_id` is the channel name or "PKI", and
`gateway_id` is `!<server id>`.

### Downlink (broker → LoRa)

The server already subscribes to `<root>/2/e/<name>/#` for each monitored
channel. Bridge mode also subscribes to `<root>/2/e/PKI/#`. A downlinked
envelope is put on the air when all of these hold:

- Bridge mode is on.
- The topic's gateway id is not this server's, so it is not our own uplink
  echoed back.
- The sender is not this server.
- The (from, id) pair is not in the seen-set: it has not been heard over LoRa,
  sent, or uplinked.
- For a channel topic: the envelope's channel hash matches a monitored channel's.
  For PKI: the destination is a node heard over LoRa (in the node-names table).
  *My call:* this keeps a broker's DMs for far-away nodes off the local air.
- The airtime budget allows it (see below).

The frame goes out unchanged: same from, id, channel hash and ciphertext. The
only changes are the hop limit, capped at 3 with hop_start left as received, and
the via-MQTT flag, which is set. The packet then goes into the seen-set.

Channel envelopes still go through the existing decrypt-and-ingest path, so
their text is stored as before.

### Seen-set

A ring of recent (from, id) pairs (*my call:* 256 entries), shared by both
directions:

- Recorded when a packet is heard over LoRa (whether or not it is uplinked),
  uplinked, or downlinked onto the air.
- Checked before either direction acts.

It is what stops a packet heard over LoRa from coming back down from the
broker, and a downlinked packet from being relayed back up.

### Airtime cap

Downlinked packets count against the existing `AirtimeBudget`. They may only be
sent while the last hour's transmit time stays at or under **10%**, or under the
region's duty limit if that is lower. That leaves headroom for the server's own
replies. Downlinks dropped for airtime are counted, and the count is shown on
the status page next to the other MQTT counters. *My call:* 10%.

### Settings

- `Settings` gains `bool mqttBridge`, appended last. This is NVS layout v11, and
  v10 blobs upgrade with bridge off.
- Validation fails with "MQTT bridge needs MQTT enabled" when the bridge is on
  and MQTT is off.
- The setting is plumbed through the same places as `globalMonitor`:
  - YAML backup/restore (`bridge: true|false` under `mqtt:`)
  - USB cfg CLI
  - web UI toggle on the MQTT card

### Status

The status JSON and page show these counters since boot: bridge on/off, uplinked,
downlinked, downlinks dropped as duplicates, and downlinks dropped for airtime.

## Approaches

1. **Extend `mqtt_ingest` in place, with pure rules split out (chosen).**
   Decisions such as uplink eligibility, downlink eligibility, header rewrite,
   the seen-set and topic building go in a pure `bridge_rules.{h,cpp}`, unit
   tested natively. `mqtt_ingest` does the publishing and subscribing, and
   `radio_link` gains a raw-frame transmit and a hook that sees every heard
   packet before the decrypt filter. This keeps one broker connection and fits
   how the repo already splits logic into testable modules.
2. **Port camillia-mt's `mqtt_bridge.cpp` wholesale.** It is proven code, but it
   is ~680 lines tied to `RhinoConfig`, its UI, the Global broker and the scan
   state. Most of it would be stubbed out, and the server would have a second
   MQTT client fighting the first.
3. **A second, separate MQTT connection only for bridging.** This is cleaner to
   switch off, but it doubles the sockets and RAM for the same broker, and both
   connections would receive every downlink.

## Constraints

- PubSubClient's buffer is 1024. An envelope of at most 256 bytes of frame plus
  the topic and ids fits.
- `radioPoll` drops undecryptable packets today. The uplink hook must sit before
  that filter so third-party PKI DMs can be published.
- Native tests run with `pio test -e native`. New pure code must be added to
  `build_src_filter`.

## Left to the builder

Log wording, exact counter names in the JSON, and the order of web UI fields on
the MQTT card. The README's "never publishes" text is updated to describe bridge
mode.
