# Chat server on the CardputerZero, and a Requests status page

## Intent

Run camillia-chat-server on the M5Stack CardputerZero (Debian on a Raspberry
Pi CM0, Cap LoRa-1262 radio) as an app opened from the Zero's launcher, doing
what the ESP32 builds do: store channel messages, serve catch-ups, bridge to
MQTT, serve the web config. Separately, give the colour-screen builds a small
status page showing which nodes are catching up right now.

## Goals

1. **Requests page** on every build that uses `status_display_lvgl.cpp` (the
   colour TFT boards, and the Zero). A fourth page after Health, Messages and
   Activity: one line per node with a catch-up in progress,
   `<name>  3/10 channels processed` (done/total channels of its round).
   Nothing for finished rounds. Empty: "No catch-ups in progress". Device
   screens only: the web config's Requests section is unchanged. Not on the
   OLED (heltec-v4) or the T-Deck Pro e-paper page.
2. **CardputerZero app**: `camillia-chat-server` in the launcher. Opening it
   starts the server and shows the same LVGL status pages on the 320x170 LCD;
   the keyboard pages through them; Esc saves and exits to the launcher, which
   stops the server.
3. **Configurable web port on the Zero**: the web config listens on a port
   other than 80 by default (18766, next to camillia-mt's 18765), set on the
   Zero itself (a port prompt on its screen), in the YAML config and with
   `cfg set`. The web config is not changed. The ESP32 builds keep port 80.
4. **Package**: `dist/camillia-chat-server-cardputer-zero-<ver>_arm64.deb`
   installing into `/usr/share/APPLaunch`, built in an arm64 Docker container
   by `linux/build.sh --deb`; CI builds it on every PR.

## Non-goals

- No background service: the server runs only while the app is open.
- No GTK/desktop build, no App Store listing or publish job (the package
  follows the store's layout so one can be added later).
- No OTA on the Zero: updates come as .deb packages. The OTA settings are
  hidden there, as camillia-mt does.
- No Wi-Fi management: the Zero's own NetworkManager connection is used; the
  AP fallback is off.

## Anti-goals

- Changing behaviour on the ESP32 boards beyond the added Requests page.
- Changing the web config.
- Forking the shared code: the Zero builds the same `src/` and
  `lib/camillia_mesh/` with board specifics behind `CS_BOARD_HEADER` and a
  Linux guard, as every other board.
- Breaking saved settings: the new web-port field is appended and older blobs
  load with the default.

## Constraints

- One program owns the radio: Camillia and the stock LoRa apps must be closed.
  If the radio cannot be opened, the app says so on screen instead of exiting
  silently.
- Pins and devices from camillia-mt `src/hal/hw_cardputer_zero.h`:
  `/dev/spidev0.1`, `/dev/gpiochip0`, DIO1 23, RST 26, BUSY 22, cap power via
  `/sys/class/leds/ext_5v_out/brightness`, RF switch on the PI4IOE5V6408 at
  0x43 on `/dev/i2c-1`. LCD 320x170 landscape on `/dev/fb0` (RGB565, 640-byte
  stride). The user needs the `spi`, `gpio`, `i2c`, `video` and `input` groups.
- Data in `~/.config/camillia-chat-server` (or `$CS_HOME`): Preferences/NVS as
  files under `nvs/`, the LittleFS contents under `fs/`, `app.log` for the last
  run.
- One instance at a time (lock file in the data directory).

## Approaches considered

- **A. Vendor camillia-mt's Linux layer into `linux/` (picked).** Copy the
  Arduino/ESP-IDF stand-ins the chat server needs (Arduino core bits,
  Preferences/NVS, filesystem, WebServer, WiFi/network, esp_* stubs) and the
  RadioLib Linux HAL and cap power/RF-switch code, with a header noting the
  camillia-mt commit they came from. Same pattern as `lib/camillia_mesh/`,
  builds stand-alone, and the user handed over the how.
- B. Fetch them from camillia-mt at a pinned commit in CMake. Less copying, but
  the stand-ins are written for camillia-mt's config headers and would need
  patching at fetch time.
- C. Rewrite the server for Linux natively (no Arduino stand-ins). Cleanest
  long term, but forks the server logic, which is an anti-goal.

## Design

### Requests page (all LVGL builds)

- `PageCycler` gets a page count (4 on LVGL builds); the bar shows four dots.
- `DisplayStatus` gains a callback copying the active rounds
  (`RequestLog::active(i)`), up to the rows the page holds.
- A pure formatter (`requestLine()` alongside `activityDetail` in
  `display_text`) builds `<name>  <done>/<total> channels processed`
  ("channel" when total is 1), with native tests. `done`/`total` are the
  popcounts of `doneMask`/`totalMask`, the same numbers the web page shows.
- Rows use the activity page's row height and font.

### CardputerZero build

- `linux/`: `CMakeLists.txt`, `Dockerfile`, `build.sh`, `app/` (vendored
  stand-ins plus `main_linux.cpp` running `setup()`/`loop()`), `hal/` (radio
  HAL, cap power, RF switch), `install/` (launch wrapper, `.desktop`, icon).
- `src/boards/cardputer_zero/`: `board_cardputer_zero.h` (selected with
  `CS_BOARD_HEADER`, `TFT_LANDSCAPE_W/H` 320x170, `CS_PLATFORM_LINUX`), a
  `display_hal` writing LVGL's RGB565 flushes to `/dev/fb0` with backlight via
  the launcher's sysfs control, and keyboard input from evdev: Space, Enter or
  Right = next page (a tap), Left = previous, P = edit the web port (digits,
  Enter saves, Esc cancels), Esc = quit. The Health page shows the web
  address with its port.
- Builds without OTA (`ota_update` reports the version only), without the
  ADS1115/ADC battery code (battery shown as absent unless the Zero exposes a
  `power_supply` gauge, left to the builder) and without Wi-Fi/AP management.
- `Settings.webPort` (uint16, appended; settings layout version bump; 0 or
  missing = the board default: 80 on ESP32, 18766 on the Zero). The web UI
  starts its server on it. YAML/`cfg` key only on the Zero; the web config does
  not show it. A change made on the screen restarts the web server on the new
  port; one made by YAML or `cfg` takes effect on the next start.

### Packaging and CI

- CPack .deb `camillia-chat-server-cardputer-zero-<ver>_arm64.deb`, version
  from `VERSION`, files under `/usr/share/APPLaunch` (bin, launch wrapper,
  `.desktop`, icon).
- `build.yml`: a job building the .deb on an arm64 runner on every PR;
  `release.yml` attaches it to releases.

## Testing

- Native tests: `requestLine()`, `PageCycler` with four pages, settings
  round-trip with `webPort` and loading a pre-`webPort` blob, port validation
  (1-65535).
- Builds: every LVGL env still builds; `linux/build.sh --deb` succeeds.
- On basil (the user's CardputerZero): install the .deb, open it from the
  launcher, confirm the status pages, the web config on the configured port,
  messages stored from the mesh and a catch-up served; Esc returns to the
  launcher.

## Left to the builder

- Exact row layout of the Requests page within the existing tiers.
- Battery reporting on the Zero, if the system exposes it.
- Which camillia-mt stand-ins are needed; trim what the chat server never
  calls.
