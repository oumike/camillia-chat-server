// CardputerZero display: the kernel's ST7789 framebuffer (/dev/fb_lcd, the
// board's udev link, or /dev/fb0), already landscape 320x170 RGB565, which is
// LVGL's own format, so flushes are row copies. Backlight is the first
// /sys/class/backlight device, as camillia-mt's cardputer_zero_display.h. No
// touch and no Wake button: the keypad drives the pages (czero_input.cpp).
#include "display_hal.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include "board.h"

namespace {

int      s_fd = -1;
uint8_t *s_fb = nullptr;
size_t   s_fbLen = 0;
uint32_t s_stride = 0;
int      s_xres = 0, s_yres = 0;
char     s_blPath[300] = "";
int      s_blMax = 0;

void findBacklight() {
    DIR *d = opendir("/sys/class/backlight");
    if (!d) return;
    while (struct dirent *e = readdir(d)) {
        if (e->d_name[0] == '.') continue;
        char maxPath[300];
        snprintf(maxPath, sizeof maxPath, "/sys/class/backlight/%s/max_brightness", e->d_name);
        if (FILE *f = fopen(maxPath, "r")) {
            if (fscanf(f, "%d", &s_blMax) != 1) s_blMax = 0;
            fclose(f);
        }
        snprintf(s_blPath, sizeof s_blPath, "/sys/class/backlight/%s/brightness", e->d_name);
        break;
    }
    closedir(d);
    if (s_blMax <= 0) s_blPath[0] = '\0';
}

}  // namespace

bool dhalBegin(char *err, size_t cap) {
    const char *dev = access("/dev/fb_lcd", F_OK) == 0 ? "/dev/fb_lcd" : "/dev/fb0";
    s_fd = open(dev, O_RDWR | O_CLOEXEC);
    if (s_fd < 0) {
        snprintf(err, cap, "cannot open %s", dev);
        return false;
    }
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    if (ioctl(s_fd, FBIOGET_VSCREENINFO, &var) < 0 || ioctl(s_fd, FBIOGET_FSCREENINFO, &fix) < 0) {
        snprintf(err, cap, "%s: no screen info", dev);
        return false;
    }
    if (var.bits_per_pixel != 16) {
        snprintf(err, cap, "%s is %u bpp, not RGB565", dev, var.bits_per_pixel);
        return false;
    }
    s_xres = (int)var.xres;
    s_yres = (int)var.yres;
    s_stride = fix.line_length;
    s_fbLen = fix.smem_len ? fix.smem_len : (size_t)s_stride * s_yres;
    void *p = mmap(nullptr, s_fbLen, PROT_READ | PROT_WRITE, MAP_SHARED, s_fd, 0);
    if (p == MAP_FAILED) {
        snprintf(err, cap, "%s: mmap failed", dev);
        return false;
    }
    s_fb = (uint8_t *)p;
    memset(s_fb, 0, s_fbLen);
    findBacklight();
    dhalBacklight(TFT_BRIGHTNESS_DEFAULT);
    return true;
}

void dhalFlush(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *px) {
    if (!s_fb) return;
    // Clip to the framebuffer: LVGL draws at TFT_LANDSCAPE_W/H.
    const int32_t cw = x + w > s_xres ? s_xres - x : w;
    for (int32_t row = 0; row < h && y + row < s_yres; ++row) {
        if (cw <= 0) break;
        memcpy(s_fb + (size_t)(y + row) * s_stride + (size_t)x * 2, px + (size_t)row * w, (size_t)cw * 2);
    }
}

bool dhalTouch(int16_t &, int16_t &) { return false; }

void dhalBacklight(uint8_t level) {
    if (!s_blPath[0]) return;
    // Never fully dark from a non-zero level (as camillia-mt).
    const int v = (level * s_blMax + 254) / 255;
    if (FILE *f = fopen(s_blPath, "w")) {
        fprintf(f, "%d\n", v);
        fclose(f);
    }
}

void dhalOff() { dhalBacklight(0); }

bool dhalWakePressed() { return false; }
