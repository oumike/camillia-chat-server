// Entry point for the chat server on the CardputerZero: src/main.cpp's setup()
// and loop() as a launcher app on the LCD. SIGINT/SIGTERM (the launcher's Home
// long-press, or systemd) and Esc on the keypad save state and leave.
// Adapted from camillia-mt linux/app/main_linux.cpp; see ../VENDORED.md.
#include <Arduino.h>

#include <signal.h>
#include <unistd.h>

#include <atomic>

#include "czero_app.h"
#include "czero_paths.h"
#include "czero_system.h"
#include "status_display.h"

void setup();
void loop();
void linuxAppFlushBeforeExit();

static std::atomic<int> s_signal{0};

static void onSignal(int sig) {
    // A second signal while the first is being handled means "now".
    if (s_signal.exchange(sig) != 0) _exit(128 + sig);
}

void czeroExit(int code) {
    linuxAppFlushBeforeExit();
    // The launcher comes back to whatever the backlight was left at.
    czeroSystemRestoreBacklight();
    fflush(stdout);
    fflush(stderr);
    // Not exit(): worker threads are still running, and static destructors
    // would pull objects out from under them.
    _exit(code);
}

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IOLBF, 0);
    czeroSetArgv(argc, argv);
    czeroMkdirs(czeroDataDir());

    struct sigaction sa = {};
    sa.sa_handler = onSignal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, nullptr);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGHUP, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);

    printf("[cs] camillia chat server for CardputerZero, data in %s\n", czeroDataDir().c_str());
    if (!czeroLockInstance()) {
        printf("[cs] already running\n");
        return 0;
    }
    if (access("/dev/fb_lcd", R_OK | W_OK) != 0 && access("/dev/fb0", R_OK | W_OK) != 0) {
        fprintf(stderr, "[cs] no usable framebuffer (/dev/fb_lcd, /dev/fb0)\n");
        return 1;
    }
    setup();
    for (;;) {
        loop();
        // loop() never blocks (the ESP32 scheduler paces it there): give the
        // core back between passes. 2 ms is well inside a LoRa packet's airtime.
        delay(2);
        if (const int sig = s_signal.load()) {
            printf("[cs] signal %d, saving and exiting\n", sig);
            czeroExit(0);
        }
        if (displayQuitRequested()) {
            printf("[cs] Esc, saving and exiting\n");
            czeroExit(0);
        }
    }
}
