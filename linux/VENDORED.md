# Vendored from camillia-mt

The CardputerZero build's Arduino/ESP-IDF stand-ins and Linux hardware layer,
from `camillia-mt` commit `f7235a0` (`linux/`). Copied by hand; carry upstream
fixes over the same way. Files keep their SPDX headers.

| File | Origin | Local edits |
|---|---|---|
| `app/shim/*` | `linux/app/shim/*` | `pgmspace.h`: `memcpy_P`/`memcmp_P` defined here (no LovyanGFX) |
| `app/arduino_app.cpp`, `czero_app.h`, `czero_process.cpp`, `czero_system.h`, `esp_linux.cpp`, `freertos_linux.cpp`, `http_client_linux.cpp`, `net_linux.cpp`, `nvs_linux.cpp`, `preferences_linux.cpp`, `serial_tty.cpp`, `web_server_linux.cpp`, `wire_linux.cpp` | `linux/app/*` | none (`czeroInstallMenuEntry` is never called) |
| `app/fs_linux.cpp`, `app/czero_paths.h` | `linux/app/*` | data dir is `$CS_HOME`, else `~/.config/camillia-chat-server` |
| `app/system_linux.cpp` | `linux/app/system_linux.cpp` | `czeroWindowed()` is a local `false` (no desktop window build) |
| `hal/linux_hal.{h,cpp}`, `hal/linux_board.{h,cpp}` | `linux/hal/*` | none |
| `app/main_linux.cpp` | `linux/app/main_linux.cpp` | rewritten: no window, no menu entry; Esc quits; `loop()` paced with `delay(2)` |
| `CMakeLists.txt`, `Dockerfile`, `build.sh` | `linux/*` | chat-server sources and package; no LovyanGFX, SDL, GTK or TinyGPS++ |

Not taken: `keys_linux`, `ble_keyboard_linux`, `czero_window` (the chat server
reads the keypad itself, `src/boards/cardputer_zero/czero_input.cpp`).
