### New
- **MQTT bridge** (off by default, needs MQTT on): links the LoRa mesh to the MQTT broker the way a Meshtastic node with uplink and downlink does. Turn it on with the toggle on the MQTT card, `mqtt.bridge: true` in the YAML config, or `cfg set mqtt ... bridge=1`.
- Bridge uplink: packets heard over LoRa on monitored channels are published to the broker still encrypted, and DMs go to the PKI topic. Packets marked not OK for MQTT, packets that came from MQTT, and the server's own packets are not published.
- Bridge downlink: the broker's packets on monitored channels are sent on air with at most 3 hops. DMs are sent only to nodes heard over LoRa, packets already heard are not repeated, and the bridge uses no more than 10% airtime (less where the region's duty cycle is lower). Discovery and Global are never bridged.
- The web Status overview has a Bridge tile showing packets bridged each way, duplicates skipped and packets dropped for airtime.
- New Requests page on the colour displays shows each catch-up in progress with how many channels have been processed.
- Support for the M5Stack CardputerZero with the Cap LoRa-1262, installed as a `.deb` launcher app attached to each release. Keypad keys switch status pages, Esc quits, P changes the web config port (default 18766), and the battery level comes from the device's fuel gauge. Not yet tested on hardware.

### Changed
- The web Messages tab shows the sender's node name, when known, next to their node ID.

### Fixed
- Received LoRa frames with no payload CRC are now dropped, so radio noise is no longer taken for a packet.
- A malformed MQTT message from the broker can no longer overflow memory and crash the server. The connection is closed and opened again.
