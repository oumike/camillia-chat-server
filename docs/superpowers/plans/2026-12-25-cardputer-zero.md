# CardputerZero App and Requests Page Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Requests status page on the LVGL builds, and the chat server as a CardputerZero launcher app packaged as an arm64 .deb.

**Architecture:** The Requests page is a fourth LVGL page fed by a new `DisplayStatus` callback and a pure formatter. The Zero build compiles the same `src/` and `lib/camillia_mesh/` with CMake against Arduino/ESP-IDF stand-ins vendored from camillia-mt's `linux/`, with a framebuffer/evdev `display_hal` in `src/boards/cardputer_zero/`.

**Tech Stack:** PlatformIO/Arduino (ESP32-S3), Unity native tests, CMake + Debian trixie arm64 Docker, LVGL 9.5, RadioLib, PubSubClient.

**Spec:** `docs/superpowers/specs/2026-12-25-cardputer-zero-design.md`

## Global Constraints

- Requests line: `<name>  <done>/<total> channels processed` ("channel" when total is 1); active rounds only; empty text `No catch-ups in progress`.
- Device screens only; the web config is not changed.
- ESP32 boards: no behaviour change beyond the fourth page; web port stays 80.
- Zero web port default 18766, NVS key `cs`/`webPort`, 1-65535.
- Zero data dir `~/.config/camillia-chat-server`, or `$CS_HOME`.
- Package `camillia-chat-server-cardputer-zero-<ver>_arm64.deb`, files under `/usr/share/APPLaunch`.
- New files carry SPDX headers; vendored files name their camillia-mt commit (`f7235a0`).
- Commits: `git commit -s`, Copilot co-author trailer, explicit paths.

## Review Focus

- A round whose `totalMask` is 0 (no DISCOVER yet): the line reads `<name>  starting`, never `0/0`.
- More active rounds than rows: show what fits, last row `+N more`.
- Radio held by another app on the Zero: app stays up, Health page shows "radio FAILED", web config still serves.
- Port prompt given non-digits, 0 or >65535: rejected, old port kept.
- Esc while the port prompt is open cancels the prompt, it does not quit.

---

### Task 1: Requests page

**Files:**
- Modify: `src/display_text.{h,cpp}`, `src/page_cycler.{h,cpp}`, `src/status_display.h`, `src/status_display_lvgl.cpp`, `src/main.cpp`
- Test: `test/test_display_text/test_main.cpp`, `test/test_page_cycler/test_main.cpp`

**Interfaces:**
- Produces: `void requestLine(const char *name, uint32_t doneMask, uint32_t totalMask, char *out, size_t cap)`; `DisplayStatus::activeRequests` = `int (*)(RoundEntry *out, int max)` (copies in `RequestLog::active` order); `DisplayStatus::requestCount` (int, all active rounds).

- [ ] Tests: `requestLine("Rhino", 0b111, 0x3FF)` → `"Rhino  3/10 channels processed"`; total 1 → `"Rhino  0/1 channel processed"`; `totalMask` 0 → `"Rhino  starting"`; long name cut by cap with no overrun. PageCycler: taps cycle 0→1→2→3→0.
- [ ] Run `pio test -e native -f test_display_text -f test_page_cycler`: FAIL.
- [ ] Implement `requestLine` (popcount via `__builtin_popcount`); `kPages = 4`.
- [ ] Run tests: PASS.
- [ ] LVGL: arrays sized 4, `s_req[kMaxActRows]`, `s_reqEmpty`; `fillRequests` shows rows `min(count, actRows)`, last row `+N more` when over; dot width for 4 dots. `main.cpp` sets `st.activeRequests` and `st.requestCount`.
- [ ] Build `pio run -e heltec-v4-expansion` and `pio run -e heltec-v4` (OLED unaffected). Commit.

### Task 2: Web port setting and Linux-safe sources

**Files:**
- Create: `src/web_port.{h,cpp}` (+ `test/test_web_port/test_main.cpp`)
- Modify: `src/web_ui.cpp` (server on `webPort()`), `lib/camillia_mesh/mesh_radio.{h,cpp}` + `VENDORED.md` (camillia-mt's `DEVICE_CARDPUTER_ZERO` branches)

**Interfaces:**
- Produces: `bool webPortParse(const char *s, uint16_t &out)` (pure); `uint16_t webPortLoad()` / `void webPortSave(uint16_t)` (Preferences, Zero only; ESP32 `webPortLoad()` returns 80); `constexpr uint16_t WEB_PORT_ZERO_DEFAULT = 18766`.

- [ ] Tests: `"18766"`→18766 true; `"1"`, `"65535"` true; `""`, `"0"`, `"65536"`, `"80a"`, `"-1"` false.
- [ ] Run, FAIL; implement; PASS.
- [ ] `WebServer s_server(80)` becomes a pointer/`begin(port)` started in `webBegin` with `webPortLoad()`.
- [ ] Build heltec-v4-expansion. Commit.

### Task 3: Zero build (CMake, shims, board, display, keys)

**Files:**
- Create: `linux/CMakeLists.txt`, `linux/Dockerfile`, `linux/build.sh`, `linux/app/*` + `linux/app/shim/*` (vendored subset), `linux/hal/linux_hal.{h,cpp}`, `linux/hal/linux_board.{h,cpp}`, `linux/app/main_linux.cpp` (chat-server version), `linux/VENDORED.md`
- Create: `src/boards/cardputer_zero/board_cardputer_zero.h`, `display_hal_czero.cpp`, `board_init_czero.cpp`, `battery_none.cpp`, `czero_input.{h,cpp}`

**Interfaces:**
- Consumes: Task 2 `webPortParse/Load/Save`.
- Produces: `bool czeroTakeKey(CzKey &k)` (evdev, non-blocking); `enum CzKey { CZ_NEXT, CZ_PREV, CZ_ESC, CZ_ENTER, CZ_BACKSPACE, CZ_DIGIT /*+digit*/, CZ_P }`; `dhal*` on `/dev/fb_lcd` or `/dev/fb0`, backlight via `/sys/class/backlight/*/brightness`.

- [ ] `status_display_lvgl.cpp`: `heap_caps_*` via shim; key navigation hook `displayKey()` (next/prev page, P opens port prompt overlay, Esc closes prompt or requests quit via `displayQuitRequested()`).
- [ ] `linux/build.sh` builds `camillia-chat-server` in Docker; binary links. Run on basil only if the user asks; otherwise confirm the binary starts under `qemu`-less check: `file` says aarch64.
- [ ] Commit.

### Task 4: Package, CI, docs

**Files:**
- Create: `linux/install/camillia-chat-server-launch`, `.desktop`, icon; CPack in `linux/CMakeLists.txt`; `scripts/build-czero.sh`
- Modify: `.github/workflows/build.yml` (arm64 .deb job), `.github/workflows/release.yml` (attach .deb), `README.md`/docs

- [ ] `linux/build.sh --deb` produces `dist/camillia-chat-server-cardputer-zero-<ver>_arm64.deb`; `dpkg-deb -c` lists `/usr/share/APPLaunch/bin/camillia-chat-server`.
- [ ] Commit.
