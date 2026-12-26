// Keypad discovery as camillia-mt's linux/ui/keyboard.cpp (f7235a0): its
// by-path link, else the first /dev/input/event* named tca8418. The kernel
// applies the Fn layer, so the arrows arrive as KEY_LEFT/KEY_RIGHT.
#include "czero_input.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <string>

#include <Arduino.h>

namespace {

const char kByPath[] = "/dev/input/by-path/platform-3f804000.i2c-event";
constexpr uint32_t kRetryMs = 3000;

int      s_fd = -1;
bool     s_escDown = false;
bool     s_tried = false;
uint32_t s_lastTryMs = 0;

bool isKeypad(int fd) {
    char name[128] = {};
    ioctl(fd, EVIOCGNAME(sizeof name - 1), name);
    return strstr(name, "tca8418") != nullptr;
}

int openKeypad() {
    const char *env = getenv("CS_KBD");
    if (env && *env) return ::open(env, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    int fd = ::open(kByPath, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0) return fd;
    if (DIR *d = opendir("/dev/input")) {
        while (dirent *e = readdir(d)) {
            if (strncmp(e->d_name, "event", 5)) continue;
            const std::string path = std::string("/dev/input/") + e->d_name;
            fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            if (isKeypad(fd)) break;
            ::close(fd);
            fd = -1;
        }
        closedir(d);
    }
    return fd;
}

CzKey map(uint16_t code, char &digit) {
    switch (code) {
    case KEY_RIGHT: case KEY_SPACE: case KEY_DOWN: return CZ_NEXT;
    case KEY_LEFT: case KEY_UP: return CZ_PREV;
    case KEY_ENTER: case KEY_KPENTER: return CZ_ENTER;
    case KEY_ESC: return CZ_ESC;
    case KEY_BACKSPACE: case KEY_DELETE: return CZ_BACKSPACE;
    case KEY_P: return CZ_P;
    default: break;
    }
    if (code >= KEY_1 && code <= KEY_0) {
        digit = "1234567890"[code - KEY_1];
        return CZ_DIGIT;
    }
    return CZ_NONE;
}

}  // namespace

bool czeroTakeKey(CzKeyEvent &k) {
    if (s_fd < 0) {
        const uint32_t now = millis();
        if (s_tried && now - s_lastTryMs < kRetryMs) return false;
        const bool first = !s_tried;
        s_tried = true;
        s_lastTryMs = now;
        s_fd = openKeypad();
        if (s_fd < 0) {
            if (first) Serial.println("[cs] keypad not found (tca8418 evdev); set CS_KBD to name one");
            return false;
        }
    }
    struct input_event ev;
    for (;;) {
        const ssize_t n = ::read(s_fd, &ev, sizeof ev);
        if (n != (ssize_t)sizeof ev) {
            if (n < 0 && errno == ENODEV) {
                ::close(s_fd);
                s_fd = -1;
                s_escDown = false;
            }
            return false;
        }
        if (ev.type == EV_KEY && ev.code == KEY_ESC) s_escDown = ev.value != 0;
        if (ev.type != EV_KEY || ev.value != 1) continue;   // presses only, no repeats
        char digit = 0;
        const CzKey key = map(ev.code, digit);
        if (key == CZ_NONE) continue;
        k.key = key;
        k.digit = digit;
        return true;
    }
}

bool czeroEscDown() { return s_escDown; }
