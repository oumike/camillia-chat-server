# camillia-chat-server
Camillia chat server

## Hardware

| Board | PlatformIO env | Release image |
|---|---|---|
| Heltec WiFi LoRa 32 V4 (OLED) | `heltec-v4` | `camillia-chat-server-heltec-v4-<tag>.bin` |
| Heltec V4 + expansion board (TFT) | `heltec-v4-expansion` | `camillia-chat-server-heltec-v4-expansion-<tag>.bin` |
| Heltec V4-R8 + Expansion Kit V2 (TFT) | `heltec-v4-r8` | `camillia-chat-server-heltec-v4-r8-<tag>.bin` |
| Seeed Wio Tracker L2 | `wio-tracker-l2` | `camillia-chat-server-wio-tracker-l2-<tag>.bin` |
| LilyGo T-Deck | `tdeck` | `camillia-chat-server-tdeck-<tag>.bin` |
| LilyGo T-Deck Pro (e-paper) | `tdeck-pro` | `camillia-chat-server-tdeck-pro-<tag>.bin` |
| LilyGo T-LoRa Pager | `tlora-pager-tft` | `camillia-chat-server-tlora-pager-tft-<tag>.bin` |
| Attaky Mesh Deck | `mesh-deck` | `camillia-chat-server-mesh-deck-<tag>.bin` |
| Elecrow ThinkNode M9 | `m9` | `camillia-chat-server-m9-<tag>.bin` |
| Elecrow CrowPanel Advance 3.5" | `crowpanel-35` | `camillia-chat-server-crowpanel-35-<tag>.bin` |
| Elecrow CrowPanel Advance 5.0" | `crowpanel-50` | `camillia-chat-server-crowpanel-50-<tag>.bin` |
| LilyGo T-Display P4 + SX1262 | `p4-amoled-sx1262` | `camillia-chat-server-p4-amoled-sx1262-<tag>.bin` |
| LilyGo T-Display P4 + LR2021 | `p4-amoled-lr2021` | `camillia-chat-server-p4-amoled-lr2021-<tag>.bin` |
| M5Stack CardputerZero + Cap LoRa-1262 | none (Linux app, `linux/`) | `camillia-chat-server-cardputer-zero-<tag>_arm64.deb` |

The expansion and V4-R8 builds use the TFT with touch; the plain board uses its
OLED. The V4-R8 build is untested on hardware.
The Wio Tracker L2 build uses its TFT with touch, and the Wake button acts as a tap.

The boards from the T-Deck down are camillia-mt's (every one but the
Cardputer, which has no PSRAM). Their envs live in `envs/*.ini` and their code
in `src/boards/<board>/`, with pins and drivers taken from camillia-mt. The
status pages scale with the screen; the T-Deck Pro shows one plain status page
on its e-paper, redrawn at most once a minute. A button stands in for a tap on
boards without touch: the trackball on the T-Deck, the wheel on the Pager,
BOOT on the M9 and P4. The CrowPanels have no battery sensing. All are
untested on hardware.

The P4 envs build with their own PlatformIO core, as in camillia-mt:
`PLATFORMIO_CORE_DIR=~/.platformio-p4 pio run -e p4-amoled-sx1262`
(`scripts/build-upload-monitor.sh -e p4-amoled-sx1262` does this for you).
The P4's ESP32-C6 needs ESP-Hosted firmware for WiFi; camillia-mt's
`flash-tdisplay-p4-c6.sh` installs the matching version.

Flash the factory image once over USB (`flash.sh`). After that, updates can
come over the air.

### CardputerZero

On the CardputerZero the chat server is a Linux app, started from the
launcher, not a firmware image. Install it from the CardputerZero App Store,
or install the release `.deb` on the device:

```
sudo apt-get install -y ./camillia-chat-server-cardputer-zero-<tag>_arm64.deb
```

Build it with `linux/build.sh --deb` (Docker, Debian trixie arm64), which
writes `dist/camillia-chat-server-cardputer-zero-<VERSION>_arm64.deb`. The
sources are the same `src/`, compiled against camillia-mt's Linux shims
(`linux/VENDORED.md`); the board lives in `src/boards/cardputer_zero/`.

The keypad drives the status pages: Space, Enter or Right for the next page,
Left for the previous one. Hold Esc for three seconds to quit to the launcher,
as in Camillia-MT (a countdown shows; a tap only cancels the port prompt). The
device's own WiFi settings apply (there is no config access point), and other
apps may hold port 80, so the web config listens on port 18766 by default: the
footer shows `<ip>:<port>`. Press P to change the port; Enter saves it and restarts the app.
State (settings, stored messages, node keys) lives in
`~/.config/camillia-chat-server`, or `$CS_HOME`; the last run's log is
`app.log` there. The battery reading is the system fuel gauge's. There is no
OTA: updates come as new `.deb` packages.

Each stable release publishes the `.deb` to the CardputerZero App Store:
`release.yml`'s `app-store` job runs M5Stack's `czdev publish` with the listing
in `linux/packaging/app-builder.json` (icon and 320x170 screenshot under
`linux/packaging/store/`), signing in with the `store` environment's
`CZDEV_CREDENTIALS` secret (the maintainer's `~/.czdev/credentials`). The store
holds a new app's first version until a maintainer has seen a video of it
running on a real CardputerZero; later versions merge on their own.

## DM commands

Direct-message the server on any of its channels and it replies to you:

- `help` — list the commands
- `status` — uptime, battery, MQTT, airtime and stored messages per channel

The server has its own Curve25519 key pair, made on first boot and kept in NVS,
and advertises the public key in its NODEINFO. DMs encrypted to that key (PKI,
which camillia-mt requires) are answered the same way; channel-key DMs, as
older Meshtastic clients send, are answered on their channel. A node that has
no key for the server yet gets it by asking: camillia-mt does this when the
first DM fails, and the next one goes through.

## Web config

Join the open `camillia-cs-<short name>` access point and browse to
`192.168.4.1`. Once a home WiFi network is set and joined, the access point is
turned off and the page is reached at the device's home-network IP, shown in
the display footer. If the home network stays down for 30 seconds, the access
point comes back.

**Send announcement** in the page header, left of the IP address, broadcasts an ANNOUNCE on the
discovery channel, up to the configured max hops, so camillia nodes that are
searching pick up this server without waiting for their next DISCOVER.

A reply to a broadcast DISCOVER waits a random 1–12 s (five full-packet
airtimes for the radio preset), so servers that hear the same DISCOVER don't
answer on top of each other. A DISCOVER addressed to this server is answered at
once. Replies may be relayed at least one hop, so a relay can repeat a reply
whose direct copy was lost.

**Community Preset**, in the Radio card, sets the server up for a local mesh
(ChiMesh, MichMesh, Freq51 and about 40 more). It sets the region, radio preset,
frequency slot and channel list as the community publishes them, plus its MQTT
broker if it has one. Before anything changes, it shows what will change and the
community's notes. Applying replaces every channel, clears all stored message
history and restarts. Presets this board's radio cannot run are greyed out.
`src/community_presets.{h,cpp}` are generated from `PROFILES` in
camillia-mt-web's `src/customize.js` by `node tools/gen_community_presets.mjs`,
so the server offers the same list as the web flasher and camillia-mt. Re-run it
when that list changes.

The **System Monitor** tab's **Requests** card shows one row per catch-up: a
node asking for every channel it shares with the server, one after another.
Rows in progress come first (the one being sent, then the queue), then the last
50 catch-ups, each with the node's name, when it started, and a wheel that
fills as each channel completes (hover it for the list). The server learns a
node's channels from its DISCOVER; until then it assumes the ones the node
asked for last time. A catch-up ends when every channel is done, or when the
node goes quiet for 2 minutes; one that stopped early says why: a send failed,
the node stopped asking, its channel was cleared, the queue was full, or it was
cancelled. **Cancel** on an active row stops that catch-up: the node's queued
requests are dropped, a reply being sent stops after the current packet, and
the node is told to stop asking. (Older camillia-mt releases ignore that and
give up after an unanswered retry instead.) For 2 minutes any request it still
sends gets the same answer instead of a reply; after that, a
node that asks again (on its next 15-minute check, or Check now) starts a new
catch-up. **Cancel all** stops every active one. The history lives in RAM and clears on restart.

The **Backup** tab exports every setting as one YAML file (it includes channel
keys and passwords) and imports one picked from your computer; importing
replaces every setting and restarts. Its **Node information** card exports
every node the server has heard a name or public key from as JSON
(`/export-nodes.json`): node ID, long and short name, when it was last heard
(Unix time once the clock is set, and seconds ago) and its public key. Node
information is export only.

## MQTT bridge

With **MQTT bridge** on (MQTT card, or `mqtt.bridge: true` in the YAML config;
off by default, needs MQTT enabled) the server also links its LoRa mesh to the
MQTT broker it already uses for storage, the way a Meshtastic node with MQTT
uplink and downlink does:

- **Uplink:** every packet heard over LoRa on a monitored channel, any port, is
  published still encrypted to `<root>/2/e/<channel>/!<server id>`. DMs are
  published to `<root>/2/e/PKI/!<server id>`. Packets the sender marked not OK
  for MQTT, packets that came from MQTT and the server's own packets are not.
- **Downlink:** packets the broker carries on a monitored channel are put on
  the air unchanged, flagged as via MQTT, with at most 3 hops. DMs go out only
  when their recipient has been heard over LoRa. Packets the server already
  heard or sent are not repeated, and downlink uses at most 10% airtime (less
  where the region's duty cycle is lower).

Storage works as before. The Status page shows packets bridged each way, the
duplicates skipped and the packets dropped for airtime. Discovery and Global
are never bridged.

## Global monitoring

Global is camillia-mt's internet chat channel. The server can keep a copy of
it: with **Monitor Global** on (MQTT card, or `mqtt.globalMonitor` in the YAML
config; on by default), it listens to Global over its home-network internet
connection and stores the text messages in their own history, separate from
the configured channels.

It only listens. The server never sends anything to Global, and it does not
serve Global history to nodes over LoRa. Global messages show up in the web
page's Messages list (pick **Global**), in the Storage counts and on the
device's screen. The sender filter applies to them as well. Needs a working
home WiFi connection; the MQTT broker setting above is not used for Global.

## Customize from the web flasher

The flasher's **Flash and Customize** on the chat server's page sets the radio,
channels (up to 20), names, home Wi-Fi, a community's MQTT broker and a boot
logo, or starts from a community profile. It applies them over USB right after
the flash. On the TFT builds the logo takes the camellia's place on the splash;
the OLED and e-paper builds have no logo. The server cannot use a broker that
needs TLS.

It speaks camillia-mt's `cfg` serial CLI (`src/cfg_cli.cpp`). `cfg caps`
reports `product=cs`, 20 channel slots, the presets this radio can run and the
logo box. `cfg set ...`, `cfg channels clear` / `cfg set channel` and
`cfg logo begin` / `data` / `end` stage changes. `cfg commit` saves them,
clears every channel's history and restarts, and `cfg abort` drops them. `role`
is refused, and `oktomqtt` is accepted and ignored: the server has no packets
of its own to publish. `cfg set mqtt ... bridge=0|1` turns the MQTT bridge on
or off.

The same USB console also takes `yaml-export` and `yaml-import`, which carry the
whole configuration as YAML.

## OTA updates

(ESP32 boards only; the CardputerZero updates by `.deb`.) The web config's **Firmware** tab checks for and installs new stable
releases, from `http://ota.camillia.sumat.org/cs-firmware` (a proxy for this
repo's GitHub releases). The device checks 20 seconds after joining WiFi and
then once a day. With **Install updates automatically** on (`ota.autoInstall`
in the YAML backup; the switch saves as soon as it is flipped), it installs a newer release itself and restarts.

Each release publishes `camillia-chat-server-<env>-<tag>-ota.bin` and a
detached ECDSA P-256 signature (`.sig`). The device checks that signature
against the public key in `src/ota_signing_pubkey.h` (the camillia-mt key)
before it switches to the new image, so plain HTTP is safe. Releases are signed
with `ota_signing_key.pem` (git-ignored), or with the `OTA_SIGNING_KEY` secret
of the `release` environment in CI.

To test a local build on a node without a release, push it over WiFi:

```
scripts/ota-push.sh <node-ip> [env]
```

It builds this checkout, signs the image with `ota_signing_key.pem` (here or in
`../camillia-mt`), uploads it to the node's `POST /ota/upload` and waits for the
node to come back on the new build. The node checks the signature just as it does
for a release. The build is labelled `<VERSION>+dev.<commit>`, which counts as
newer than the release it was built from and older than the next one, so the
next release replaces it as usual. The env defaults to the one the node reports.
