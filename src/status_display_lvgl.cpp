// Status display for the colour TFT builds: LVGL 9.5 (spec §6). Laid out for
// 320x240 and scaled from the panel's landscape size (TFT_LANDSCAPE_W/H): font
// tier, row heights and how many rows each page shows follow the panel. Panel,
// backlight, touch and the Wake button are behind display_hal.h, one file per
// board. The plain V4 builds status_display_oled.cpp instead (platformio.ini
// build_src_filter).
#include "status_display.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <vector>
#include <lvgl.h>
#include "battery_level.h"
#include "board.h"
#include "cs_server.h"
#include "display_hal.h"
#include "display_text.h"
#include "logo_store.h"
#include "mesh_channel_plan.h"
#include "page_cycler.h"
#if defined(DEVICE_CARDPUTER_ZERO)
#include "boards/cardputer_zero/czero_input.h"
#include "esc_hold.h"
#include "port_prompt.h"
#include "web_port.h"
#endif

namespace {

constexpr int32_t  kW = TFT_LANDSCAPE_W, kH = TFT_LANDSCAPE_H;
constexpr int32_t  kBufLines = 40;
constexpr uint32_t kSplashMs = 3000;

// Size tier from the panel height: 0 = up to ~240 px (the original layout),
// 1 = 320 px class, 2 = 480 px and up.
constexpr int kTier = kH >= 450 ? 2 : kH >= 300 ? 1 : 0;
constexpr int kMargin = kTier == 2 ? 12 : kTier == 1 ? 8 : 6;
constexpr int kFlowerScale = kTier == 2 ? 2 : 1;

// Upper bounds for the per-page row arrays; the counts actually shown are
// worked out from the panel in computeLayout().
constexpr int kMaxFeedRows = 16, kMaxActRows = 24, kMaxChanSlots = 24;

struct Fonts {
    const lv_font_t *small;    // health rows, message headers, footer, clock
    const lv_font_t *body;     // message text, activity rows
    const lv_font_t *big;      // empty-page notes
    const lv_font_t *title;    // status bar title
    const lv_font_t *splash1, *splash2, *splash3;
};

Fonts fonts() {
    if (kTier == 2)
        return {&lv_font_montserrat_20, &lv_font_montserrat_24, &lv_font_montserrat_28, &lv_font_montserrat_24,
                &lv_font_montserrat_28, &lv_font_montserrat_24, &lv_font_montserrat_20};
    if (kTier == 1)
        return {&lv_font_montserrat_14, &lv_font_montserrat_16, &lv_font_montserrat_20, &lv_font_montserrat_16,
                &lv_font_montserrat_24, &lv_font_montserrat_20, &lv_font_montserrat_14};
    return {&lv_font_montserrat_12, &lv_font_montserrat_14, &lv_font_montserrat_16, &lv_font_montserrat_14,
            &lv_font_montserrat_20, &lv_font_montserrat_16, &lv_font_montserrat_12};
}

int32_t lh(const lv_font_t *f) { return lv_font_get_line_height(f); }

// Geometry, filled once by computeLayout(). At 320x240 it reproduces the
// original fixed layout (bar 20, footer 16, 16 px health rows, 31 px feed
// steps, 20 px activity rows).
struct Layout {
    int32_t barH, footH, pageH;
    int32_t rowH;                     // health page
    int32_t feedStep, feedHeadH;      // message feed
    int32_t actStep;                  // activity
    int     chanCols, chanRows, feedRows, actRows;
} L;

int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

void computeLayout() {
    const Fonts F = fonts();
    L.barH = lh(F.title) + (kTier == 0 ? 4 : 8);
    L.footH = lh(F.small) + (kTier == 0 ? 1 : 4);
    L.pageH = kH - L.barH - L.footH;
    L.rowH = lh(F.small) + 1;
    L.feedHeadH = lh(F.small);
    L.feedStep = lh(F.small) + lh(F.body) + (kTier == 0 ? 0 : 4);
    L.actStep = lh(F.body) + (kTier == 0 ? 4 : 6);
    L.chanCols = kW >= 600 ? 3 : 2;
    // Health page: 4 rows above the channel block, 2 below.
    const int chanRows = (int)((L.pageH - 3) / L.rowH) - 6;
    L.chanRows = clampi(chanRows, 1, kMaxChanSlots / L.chanCols);
    L.feedRows = clampi((int)((L.pageH - 3) / L.feedStep), 1, kMaxFeedRows);
    L.actRows = clampi((int)((L.pageH - 1) / L.actStep), 1, kMaxActRows);
}

// camillia-mt's "Camillia Dark" theme preset (kUiThemePresets[0]) and splash text colours.
constexpr uint16_t kBgMain = 0x0843, kPanelBg = 0x1065, kPanelAlt = 0x18A7, kAccent = 0xDA8E;
constexpr uint32_t kTextMain = 0xF3F6FA, kTextDim = 0xB7C0CC;

bool          s_off = false;
lv_display_t *s_disp = nullptr;
uint8_t      *s_buf1 = nullptr, *s_buf2 = nullptr;

lv_obj_t      *s_splash = nullptr;
lv_draw_buf_t *s_splashBuf = nullptr;
uint32_t       s_splashUntilMs = 0;
uint16_t      *s_logoPx = nullptr;   // the stored logo, rendered (PSRAM)
lv_draw_buf_t  s_logoBuf;

lv_obj_t *s_main = nullptr;
lv_obj_t *s_barRight = nullptr;
lv_obj_t *s_footId = nullptr, *s_footIp = nullptr;
constexpr int kPageCount = 4;   // health, messages, activity, requests (PageCycler)
lv_obj_t *s_dots[kPageCount];
lv_obj_t *s_page[kPageCount];
lv_obj_t *s_p1[6];                       // page 1 single rows
lv_obj_t *s_p1Chan[kMaxChanSlots];       // page 1 store rows, in columns
lv_obj_t *s_msgHead[kMaxFeedRows], *s_msgText[kMaxFeedRows], *s_msgEmpty = nullptr;
lv_obj_t *s_act[kMaxActRows], *s_actEmpty = nullptr;
lv_obj_t *s_req[kMaxActRows], *s_reqEmpty = nullptr;

PageCycler s_cycler;
bool       s_started = false;    // splash over, cycler running
int        s_shownPage = -1;
uint8_t    s_blLevel = TFT_BRIGHTNESS_DEFAULT;
uint32_t   s_lastFillMs = 0;

StoredMsg     s_msgs[kMaxFeedRows];
int8_t        s_msgSlots[kMaxFeedRows];
ActivityEntry s_acts[kMaxActRows];
RoundEntry    s_reqs[kMaxActRows];

// ── Colour helpers (blend565 is camillia-mt's) ───────────────────────────────
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

uint16_t blend565(uint16_t c1, uint16_t c2, uint8_t t) {
    int r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
    int r2 = (c2 >> 11) & 0x1F, g2 = (c2 >> 5) & 0x3F, b2 = c2 & 0x1F;
    int r = r1 + ((r2 - r1) * t) / 255;
    int g = g1 + ((g2 - g1) * t) / 255;
    int b = b1 + ((b2 - b1) * t) / 255;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

lv_color_t c565(uint16_t c) {
    const uint8_t r = (c >> 11) & 0x1F, g = (c >> 5) & 0x3F, b = c & 0x1F;
    return lv_color_make((uint8_t)((r << 3) | (r >> 2)), (uint8_t)((g << 2) | (g >> 4)),
                         (uint8_t)((b << 3) | (b >> 2)));
}

void fail(const char *reason) {
    Serial.printf("[cs] display: %s\n", reason);
    dhalOff();   // don't leave a lit black panel
    s_off = true;
}

uint32_t tickMs() { return millis(); }

// ── LVGL glue (camillia-mt lvglFlush / lvglTouchRead) ───────────────────────
void flushCb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    const int32_t w = area->x2 - area->x1 + 1;
    const int32_t h = area->y2 - area->y1 + 1;
    dhalFlush(area->x1, area->y1, w, h, (const uint16_t *)px_map);
    lv_display_flush_ready(disp);
}

// Touch-failure handling lives in the back end: dhalTouch() is false once touch is off.
void touchReadCb(lv_indev_t *indev, lv_indev_data_t *data) {
    LV_UNUSED(indev);
    data->state = LV_INDEV_STATE_RELEASED;
    int16_t tx = 0, ty = 0;
    if (dhalTouch(tx, ty)) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = tx;
        data->point.y = ty;
    }
}

void onTap(lv_event_t *e) {
    LV_UNUSED(e);
    if (s_started) s_cycler.tap(millis());
}

// ── Object helpers ───────────────────────────────────────────────────────────
// Plain container: unstyled, not clickable (taps fall through to the screen),
// not scrollable.
lv_obj_t *mkBox(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    return o;
}

lv_obj_t *mkText(lv_obj_t *parent, const lv_font_t *font, lv_color_t col, const char *text) {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, col, 0);
    lv_label_set_text(l, text);
    return l;
}

// One fixed-size line, cut with "..." by LVGL when too wide.
lv_obj_t *mkRow(lv_obj_t *parent, const lv_font_t *font, lv_color_t col, int32_t x, int32_t y, int32_t w) {
    lv_obj_t *l = mkText(parent, font, col, "");
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_size(l, w, lv_font_get_line_height(font));
    return l;
}

void setText(lv_obj_t *l, const char *s) {
    const char *cur = lv_label_get_text(l);
    if (!cur || strcmp(cur, s) != 0) lv_label_set_text(l, s);
}

void setVisible(lv_obj_t *o, bool on) {
    if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
    else    lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// ── Splash: camillia-mt drawBootSplash, colour camellia on an lv_canvas ─────
void px(lv_draw_buf_t *b, int x, int y, uint16_t c) {
    if (x < 0 || y < 0 || x >= (int)b->header.w || y >= (int)b->header.h) return;
    ((uint16_t *)(b->data + (size_t)y * b->header.stride))[x] = c;
}

// Disc (fill) or ring (edge), close to LovyanGFX fillCircle/drawCircle. The
// ring is kFlowerScale px wide so the outline keeps its weight when scaled.
void circle(lv_draw_buf_t *b, int cx, int cy, int r, uint16_t c, bool ringOnly) {
    const int outer = r * r + r, inner = (r - kFlowerScale + 1) * (r - kFlowerScale + 1) - (r - kFlowerScale + 1);
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++) {
            const int d = dx * dx + dy * dy;
            if (d <= outer && (!ringOnly || d > inner)) px(b, cx + dx, cy + dy, c);
        }
}

// drawCamelliaMark at scale kFlowerScale (camillia-mt's flowerScale), alpha 255.
void drawCamellia(lv_draw_buf_t *b, int cx, int cy) {
    constexpr int k = kFlowerScale;
    const uint16_t PETAL_OUTER = 0xF9CF, PETAL_MID = 0xFADF, PETAL_INNER = 0xFF7D;
    const uint16_t PETAL_EDGE = 0xD8A7, CENTER = 0xFD20, CENTER_DOT = 0xFEA0;
    const uint16_t STEM = 0x64EC, LEAF_DARK = 0x2C87, LEAF_LIGHT = 0x3D68;
    auto ring = [&](int n, float phase, int ox, int oy, int r0, int r1, uint16_t col, bool edge) {
        for (int i = 0; i < n; i++) {
            const float a = ((float)i * 2.0f * (float)M_PI / (float)n) + phase;
            const int x = cx + (int)lroundf((float)(ox * k) * cosf(a));
            const int y = cy + (int)lroundf((float)(oy * k) * sinf(a));
            const int r = ((i & 1) ? r1 : r0) * k;
            circle(b, x, y, r, col, false);
            if (edge) circle(b, x, y, r, PETAL_EDGE, true);
        }
    };
    ring(10, 0.16f, 23, 18, 11, 12, PETAL_OUTER, true);
    ring(8, 0.42f, 13, 10, 9, 9, PETAL_MID, true);
    ring(5, 0.20f, 6, 5, 6, 6, PETAL_INNER, false);
    circle(b, cx, cy, 6 * k, CENTER, false);
    circle(b, cx, cy, 6 * k, 0xD4C0, true);
    for (int i = 0; i < 10; i++) {
        const float a = (float)i * 2.0f * (float)M_PI / 10.0f;
        circle(b, cx + (int)lroundf(4.0f * k * cosf(a)), cy + (int)lroundf(4.0f * k * sinf(a)), k, CENTER_DOT,
               false);
    }
    for (int y = 0; y < 17 * k; y++)                // stem: 3x17 round rect, radius 1 (scaled)
        for (int x = 0; x < 3 * k; x++)
            if (!((x < k || x >= 2 * k) && (y < k || y >= 16 * k))) px(b, cx - k + x, cy + 20 * k + y, STEM);
    circle(b, cx - 21 * k, cy + 28 * k, 8 * k, LEAF_DARK, false);
    circle(b, cx - 14 * k, cy + 30 * k, 6 * k, LEAF_LIGHT, false);
    circle(b, cx + 21 * k, cy + 29 * k, 8 * k, LEAF_DARK, false);
    circle(b, cx + 14 * k, cy + 31 * k, 6 * k, LEAF_LIGHT, false);
}

// Where the splash title block ends (y), shared by buildSplash() and logoBox().
int32_t splashTitleEnd() {
    const Fonts F = fonts();
    return 22 + lh(F.splash1) + 2 + lh(F.splash2) + 2 + lh(F.splash3) + 2;
}

// The band between the title block and the card's foot, inset 20 px at the
// sides and 4 px top and bottom: the flower's place, and the logo's box.
void logoBox(uint16_t &w, uint16_t &h) {
    w = (uint16_t)(kW - 40);
    h = (uint16_t)((kH - 10 - 40) - splashTitleEnd() - 8);
}

void buildSplash() {
    const uint16_t bgTop = blend565(kBgMain, kPanelBg, 96);
    const uint16_t cardEdge = blend565(kPanelBg, kAccent, 66);
    const uint16_t cardEdgeHi = blend565(kPanelAlt, kAccent, 92);
    const uint16_t dimCol = blend565(rgb565(0xB7, 0xC0, 0xCC), kPanelBg, 72);

    s_splash = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_splash);
    lv_obj_remove_flag(s_splash, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_splash, c565(bgTop), 0);
    lv_obj_set_style_bg_grad_color(s_splash, c565(kBgMain), 0);
    lv_obj_set_style_bg_grad_dir(s_splash, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(s_splash, LV_OPA_COVER, 0);

    // Card: 10 px margin, radius 12, two edge lines (cardEdge, cardEdgeHi inset 1).
    lv_obj_t *card = mkBox(s_splash, 10, 10, kW - 20, kH - 20);
    lv_obj_set_style_bg_color(card, c565(kPanelBg), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, c565(cardEdge), 0);
    lv_obj_t *edge = mkBox(s_splash, 11, 11, kW - 22, kH - 22);
    lv_obj_set_style_radius(edge, 12, 0);
    lv_obj_set_style_border_width(edge, 1, 0);
    lv_obj_set_style_border_color(edge, c565(cardEdgeHi), 0);

    // Title block from y 22 (y 22 / 44 / 64 at tier 0).
    const Fonts F = fonts();
    const int32_t y1 = 22, y2 = y1 + lh(F.splash1) + 2, y3 = y2 + lh(F.splash2) + 2;
    const int32_t titleEnd = splashTitleEnd();
    lv_obj_align(mkText(s_splash, F.splash1, lv_color_hex(kTextMain), "Camillia"), LV_ALIGN_TOP_MID, 0, y1);
    lv_obj_align(mkText(s_splash, F.splash2, lv_color_hex(kTextMain), "Chat Server"), LV_ALIGN_TOP_MID, 0, y2);
    lv_obj_align(mkText(s_splash, F.splash3, c565(dimCol), "v" CS_VERSION), LV_ALIGN_TOP_MID, 0, y3);

    // A logo sent with `cfg logo` takes the flower's place, centred in the same
    // band; the flasher has already fitted it to the box and flattened it on the
    // card colour.
    std::vector<uint8_t> png;
    if (logoLoad(png)) {
        uint16_t w, h;
        logoBox(w, h);
        s_logoPx = logoRender565(png.data(), png.size(), w, h, kPanelBg);
        if (s_logoPx) {
            lv_draw_buf_init(&s_logoBuf, w, h, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO, s_logoPx, (uint32_t)w * h * 2);
            lv_obj_t *img = lv_canvas_create(s_splash);
            lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
            lv_canvas_set_draw_buf(img, &s_logoBuf);
            lv_obj_set_pos(img, (kW - w) / 2, (titleEnd + (kH - 10 - 40)) / 2 - h / 2);
            return;
        }
    }

    // Flower centred between the title block and cardY + cardH - 40, as in
    // drawBootSplash. 80x76 canvas per scale step, mark centre at (40, 32).
    constexpr int k = kFlowerScale;
    s_splashBuf = lv_draw_buf_create(80 * k, 76 * k, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    if (!s_splashBuf) return;   // splash without the flower
    lv_obj_t *canvas = lv_canvas_create(s_splash);
    lv_obj_remove_flag(canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_canvas_set_draw_buf(canvas, s_splashBuf);
    lv_canvas_fill_bg(canvas, c565(kPanelBg), LV_OPA_COVER);
    drawCamellia(s_splashBuf, 40 * k, 32 * k);
    lv_obj_set_pos(canvas, kW / 2 - 40 * k, (titleEnd + (kH - 10 - 40)) / 2 - 32 * k);
    lv_obj_invalidate(canvas);
}

void endSplash() {
    lv_screen_load(s_main);
    if (s_splash) lv_obj_delete(s_splash);   // deletes the canvas before its buffer goes
    s_splash = nullptr;
    if (s_splashBuf) lv_draw_buf_destroy(s_splashBuf);
    s_splashBuf = nullptr;
    if (s_logoPx) heap_caps_free(s_logoPx);
    s_logoPx = nullptr;
}

// ── Main screen ──────────────────────────────────────────────────────────────
void buildMain() {
    const lv_color_t text = lv_color_hex(kTextMain), dim = lv_color_hex(kTextDim), accent = c565(kAccent);
    s_main = lv_obj_create(NULL);
    lv_obj_remove_style_all(s_main);
    lv_obj_remove_flag(s_main, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_main, c565(kBgMain), 0);
    lv_obj_set_style_bg_opa(s_main, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(s_main, onTap, LV_EVENT_CLICKED, nullptr);

    const Fonts F = fonts();
    const int32_t m = kMargin, rowW = kW - 2 * m;

    // Status bar: title left; clock + battery, then a dot per page, right.
    const int32_t dot = kTier == 0 ? 6 : kTier == 1 ? 8 : 12, dotGap = dot + dot / 2;
    const int32_t dotsW = (kPageCount - 1) * dotGap + dot + 4;
    lv_obj_t *bar = mkBox(s_main, 0, 0, kW, L.barH);
    lv_obj_set_style_bg_color(bar, c565(kPanelBg), 0);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
    lv_obj_t *title = mkRow(bar, F.title, text, m - 2, (L.barH - lh(F.title)) / 2, kW * 17 / 32);
    lv_label_set_text(title, "Camillia Chat Server");
    const int32_t rightX = kW * 17 / 32 + 6;
    s_barRight = mkRow(bar, F.small, text, rightX, (L.barH - lh(F.small)) / 2, kW - rightX - dotsW - 6);
    lv_obj_set_style_text_align(s_barRight, LV_TEXT_ALIGN_RIGHT, 0);
    for (int i = 0; i < kPageCount; i++) {
        s_dots[i] = mkBox(bar, kW - dotsW + i * dotGap, (L.barH - dot) / 2, dot, dot);
        lv_obj_set_style_radius(s_dots[i], LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(s_dots[i], LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(s_dots[i], dim, 0);
    }

    // Footer, on every page: node identity left, IP address right (both shown
    // nowhere else).
    const int32_t ipW = kW * 3 / 8;
    lv_obj_t *foot = mkBox(s_main, 0, kH - L.footH, kW, L.footH);
    lv_obj_set_style_bg_color(foot, c565(kPanelBg), 0);
    lv_obj_set_style_bg_opa(foot, LV_OPA_COVER, 0);
    s_footId = mkRow(foot, F.small, accent, m - 2, (L.footH - lh(F.small)) / 2, kW - ipW - 2 * m);
    s_footIp = mkRow(foot, F.small, text, kW - ipW - m + 2, (L.footH - lh(F.small)) / 2, ipW);
    lv_obj_set_style_text_align(s_footIp, LV_TEXT_ALIGN_RIGHT, 0);

    for (int i = 0; i < kPageCount; i++) {
        s_page[i] = mkBox(s_main, 0, L.barH, kW, L.pageH);
        setVisible(s_page[i], false);
    }

    // Page 1: health. Four rows, the store block (chanRows x chanCols), two rows.
    auto rowY = [](int row) { return (int32_t)(3 + row * L.rowH); };
    for (int i = 0; i < 4; i++) s_p1[i] = mkRow(s_page[0], F.small, text, m, rowY(i), rowW);
    const int32_t colGap = m, colW = (rowW - colGap * (L.chanCols - 1)) / L.chanCols;
    for (int i = 0; i < L.chanRows * L.chanCols; i++)
        s_p1Chan[i] = mkRow(s_page[0], F.small, dim, m + (i % L.chanCols) * (colW + colGap),
                            rowY(4 + i / L.chanCols), colW);
    s_p1[4] = mkRow(s_page[0], F.small, text, m, rowY(4 + L.chanRows), rowW);
    s_p1[5] = mkRow(s_page[0], F.small, text, m, rowY(5 + L.chanRows), rowW);

    // Page 2: message feed, two lines per message.
    for (int i = 0; i < L.feedRows; i++) {
        s_msgHead[i] = mkRow(s_page[1], F.small, accent, m, 3 + i * L.feedStep, rowW);
        s_msgText[i] = mkRow(s_page[1], F.body, text, m, 3 + i * L.feedStep + L.feedHeadH, rowW);
    }
    s_msgEmpty = mkText(s_page[1], F.big, dim, "No messages yet");
    lv_obj_align(s_msgEmpty, LV_ALIGN_CENTER, 0, 0);

    // Page 3: sync activity.
    for (int i = 0; i < L.actRows; i++) s_act[i] = mkRow(s_page[2], F.body, text, m, 1 + i * L.actStep, rowW);
    s_actEmpty = mkText(s_page[2], F.big, dim, "No sync activity yet");
    lv_obj_align(s_actEmpty, LV_ALIGN_CENTER, 0, 0);

    // Page 4: catch-ups in progress, one line each.
    for (int i = 0; i < L.actRows; i++) s_req[i] = mkRow(s_page[3], F.body, text, m, 1 + i * L.actStep, rowW);
    s_reqEmpty = mkText(s_page[3], F.big, dim, "No catch-ups in progress");
    lv_obj_align(s_reqEmpty, LV_ALIGN_CENTER, 0, 0);
}

// ── Fill ─────────────────────────────────────────────────────────────────────
void fillBar(const DisplayStatus &st) {
    char clock[8] = "";
    if (st.clockSet) {
        time_t t = time(nullptr);
        struct tm tm;
        localtime_r(&t, &tm);
        snprintf(clock, sizeof clock, "%02d:%02d", tm.tm_hour, tm.tm_min);
    }
    char batt[16];
    if (st.battState == BATT_EXTERNAL) {
        snprintf(batt, sizeof batt, "%s", LV_SYMBOL_CHARGE);
    } else if (st.battState == BATT_ABSENT) {
        snprintf(batt, sizeof batt, "%s --", LV_SYMBOL_BATTERY_EMPTY);
    } else {
        const char *icon = st.battPct >= 90 ? LV_SYMBOL_BATTERY_FULL : st.battPct >= 65 ? LV_SYMBOL_BATTERY_3
                         : st.battPct >= 40 ? LV_SYMBOL_BATTERY_2 : st.battPct >= 15 ? LV_SYMBOL_BATTERY_1
                         : LV_SYMBOL_BATTERY_EMPTY;
        snprintf(batt, sizeof batt, "%s %u%%", icon, (unsigned)st.battPct);
    }
    char buf[32];
    snprintf(buf, sizeof buf, "%s%s%s", clock, clock[0] ? "  " : "", batt);
    setText(s_barRight, buf);
}

void fillFooter(const DisplayStatus &st) {
    const Settings *s = st.settings;
    char id[64];
    snprintf(id, sizeof id, "%s  !%08x  (%s)", s ? s->longName : "", (unsigned)st.nodeId, s ? s->shortName : "");
    setText(s_footId, id);
    char buf[40];
    if (!st.ip[0]) snprintf(buf, sizeof buf, "IP --");
    else snprintf(buf, sizeof buf, "%s%s", strncmp(st.ip, "AP ", 3) == 0 ? "" : "IP ", st.ip);
    setText(s_footIp, buf);
}

void nameOf(const DisplayStatus &st, uint32_t id, char *out, size_t cap) {
    if (st.names) st.names->displayName(id, out, cap);
    else snprintf(out, cap, "!%08x", (unsigned)id);
}

const char *chanOf(const DisplayStatus &st, int slot) {
    return st.chanName ? st.chanName(slot) : nullptr;
}

void fillHealth(const DisplayStatus &st) {
    const Settings *s = st.settings;
    char buf[96], t1[16];
    const char *preset = s && s->modemPreset < PRESET_COUNT ? kPresets[s->modemPreset].channelName : "?";
    snprintf(buf, sizeof buf, "Region %s  Preset %s", s ? s->region : "?", preset);
    setText(s_p1[0], buf);
    snprintf(buf, sizeof buf, "MQTT %s  rx %u  decrypted %u", st.mqtt ? st.mqtt : "?", (unsigned)st.mqttRx,
             (unsigned)st.mqttDecrypted);
    setText(s_p1[1], buf);
    if (st.haveLastRx) {
        formatUptime(st.lastRxAgeSec, t1, sizeof t1);
        snprintf(buf, sizeof buf, "Last RX %s ago  %.0f dBm  %.1f dB", t1, st.lastRssi, st.lastSnr);
    } else {
        snprintf(buf, sizeof buf, "Last RX none yet");
    }
    setText(s_p1[2], buf);
    if (st.dutyLimitPct >= 100) snprintf(buf, sizeof buf, "Airtime (1 h) %.1f%% / none", st.airtimePct);
    else snprintf(buf, sizeof buf, "Airtime (1 h) %.1f%% / %u%%", st.airtimePct, (unsigned)st.dutyLimitPct);
    setText(s_p1[3], buf);
    // As many channels as the store block holds, in store order. Beyond that,
    // the busiest that fit and a "+N more" line for the rest.
    const int kSlots = L.chanRows * L.chanCols;
    const bool overflow = st.chanCount > kSlots;
    const int shown = overflow ? kSlots - 1 : st.chanCount;
    int order[CS_MAX_STORES];
    for (int i = 0; i < st.chanCount; i++) order[i] = i;
    if (overflow) {
        for (int i = 1; i < st.chanCount; i++)
            for (int j = i; j > 0 && st.chanCounts[order[j]] > st.chanCounts[order[j - 1]]; j--) {
                int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
            }
    }
    for (int i = 0; i < kSlots; i++) {
        if (i < shown) {
            const char *n = chanOf(st, order[i]);
            snprintf(buf, sizeof buf, "#%s  %d/%d", n && n[0] ? n : "?", st.chanCounts[order[i]],
                     st.chanCapacity);
        } else if (overflow && i == shown) {
            int rest = 0;
            for (int k = shown; k < st.chanCount; k++) rest += st.chanCounts[order[k]];
            snprintf(buf, sizeof buf, "+%d more  %d msgs", st.chanCount - shown, rest);
        } else {
            snprintf(buf, sizeof buf, "%s", i == 0 ? "No channels configured" : "");
        }
        setText(s_p1Chan[i], buf);
    }
    snprintf(buf, sizeof buf, "Flash %u / %u KB   PSRAM free %u KB", (unsigned)st.flashUsedKB,
             (unsigned)st.flashTotalKB, (unsigned)st.psramFreeKB);
    setText(s_p1[4], buf);
    formatUptime(st.uptimeSec, t1, sizeof t1);
    char batt[24];
    if (st.battState == BATT_PRESENT) snprintf(batt, sizeof batt, "%.2f V %u%%", st.battVolts, (unsigned)st.battPct);
    else snprintf(batt, sizeof batt, "USB");
    snprintf(buf, sizeof buf, "Up %s   %s   %s", t1, st.clockSet ? "clock set" : "clock not set", batt);
    setText(s_p1[5], buf);
}

void fillFeed(const DisplayStatus &st) {
    const int n = st.newestMessages ? st.newestMessages(s_msgs, s_msgSlots, L.feedRows) : 0;
    const uint32_t nowUnix = st.clockSet ? (uint32_t)time(nullptr) : 0;
    char head[96], name[32], age[8], text[CS_MAX_TEXT + 8];
    for (int i = 0; i < L.feedRows; i++) {
        setVisible(s_msgHead[i], i < n);
        setVisible(s_msgText[i], i < n);
        if (i >= n) continue;
        const StoredMsg &m = s_msgs[i];
        const char *chan = chanOf(st, s_msgSlots[i]);
        nameOf(st, m.from, name, sizeof name);
        formatAge(messageAgeSec(m, nowUnix, st.clockSet, st.uptimeSec), age, sizeof age);
        snprintf(head, sizeof head, "#%s  %s  %s%s", chan && chan[0] ? chan : "?", name, age,
                 m.source == SRC_MQTT ? "  MQTT" : "");
        setText(s_msgHead[i], head);
        // Cap above the 200-byte text so oneLine only flattens line breaks; the
        // label cuts to its width with "..." (Montserrat here has no U+2026).
        oneLine(m.text, text, sizeof text);
        setText(s_msgText[i], text);
    }
    setVisible(s_msgEmpty, n == 0);
}

void fillActivity(const DisplayStatus &st) {
    const int n = st.newestActivity ? st.newestActivity(s_acts, L.actRows) : 0;
    char line[128], name[32], age[8], detail[80];
    for (int i = 0; i < L.actRows; i++) {
        setVisible(s_act[i], i < n);
        if (i >= n) continue;
        const ActivityEntry &e = s_acts[i];
        formatAge(st.uptimeSec >= e.uptimeSec ? st.uptimeSec - e.uptimeSec : 0, age, sizeof age);
        if (e.kind == ACT_HELD) snprintf(name, sizeof name, "-");
        else nameOf(st, e.node, name, sizeof name);
        activityDetail(e, chanOf(st, e.chanSlot), detail, sizeof detail);
        snprintf(line, sizeof line, "%s  %s  %s", age, name, detail);
        setText(s_act[i], line);
    }
    setVisible(s_actEmpty, n == 0);
}

void fillRequests(const DisplayStatus &st) {
    const int total = st.requestCount;
    // Over the page: the rows that fit, the last one counting the rest.
    const bool over = total > L.actRows;
    const int want = over ? L.actRows - 1 : L.actRows;
    const int n = st.activeRequests ? st.activeRequests(s_reqs, want) : 0;
    char line[96], name[32];
    for (int i = 0; i < L.actRows; i++) {
        const bool more = over && i == n;
        setVisible(s_req[i], i < n || more);
        if (more) {
            snprintf(line, sizeof line, "+%d more", total - n);
            setText(s_req[i], line);
        }
        if (i >= n) continue;
        nameOf(st, s_reqs[i].node, name, sizeof name);
        requestLine(name, s_reqs[i].doneMask, s_reqs[i].totalMask, line, sizeof line);
        setText(s_req[i], line);
    }
    setVisible(s_reqEmpty, total == 0);
}


#if defined(DEVICE_CARDPUTER_ZERO)
// ── CardputerZero keypad: pages, the web-port prompt, quit ──────────────────
PortPrompt s_prompt;
lv_obj_t  *s_promptBox = nullptr, *s_promptText = nullptr, *s_promptHint = nullptr;
bool       s_quit = false, s_restart = false;
EscHold    s_esc;
lv_obj_t  *s_quitBox = nullptr, *s_quitText = nullptr;
int        s_quitShownSec = -1;

void buildPrompt() {
    const Fonts F = fonts();
    s_promptBox = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_promptBox);
    lv_obj_remove_flag(s_promptBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(s_promptBox, kW - 40, kH - 50);
    lv_obj_center(s_promptBox);
    lv_obj_set_style_bg_color(s_promptBox, c565(kPanelAlt), 0);
    lv_obj_set_style_bg_opa(s_promptBox, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(s_promptBox, c565(kAccent), 0);
    lv_obj_set_style_border_width(s_promptBox, 2, 0);
    lv_obj_set_style_radius(s_promptBox, 6, 0);
    lv_obj_t *title = mkText(s_promptBox, F.body, lv_color_hex(kTextMain), "Web config port");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 8);
    s_promptText = mkText(s_promptBox, F.big, c565(kAccent), "");
    lv_obj_align(s_promptText, LV_ALIGN_CENTER, 0, 0);
    s_promptHint = mkText(s_promptBox, F.small, lv_color_hex(kTextDim), "");
    lv_obj_align(s_promptHint, LV_ALIGN_BOTTOM_MID, 0, -8);
    setVisible(s_promptBox, false);
}

void showPrompt() {
    if (!s_promptBox) buildPrompt();
    char buf[16];
    snprintf(buf, sizeof buf, "%s_", s_prompt.text());
    lv_label_set_text(s_promptText, buf);
    lv_label_set_text(s_promptHint, s_prompt.invalid() ? "1-65535 only" : "Enter saves and restarts \xC2\xB7 Esc cancels");
    lv_obj_set_style_text_color(s_promptHint, s_prompt.invalid() ? lv_color_hex(0xFF6060) : lv_color_hex(kTextDim), 0);
    lv_obj_align(s_promptText, LV_ALIGN_CENTER, 0, 0);
    lv_obj_align(s_promptHint, LV_ALIGN_BOTTOM_MID, 0, -8);
    setVisible(s_promptBox, s_prompt.isOpen());
}

char promptChar(const CzKeyEvent &k) {
    switch (k.key) {
    case CZ_DIGIT: return k.digit;
    case CZ_BACKSPACE: return '\b';
    case CZ_ENTER: return '\r';
    default: return 0;
    }
}

void promptKey(char c, uint32_t now) {
    s_cycler.wake(now);
    uint16_t port = 0;
    const PortPrompt::Result r = s_prompt.key(c, port);
    if (r == PortPrompt::SAVED) {
        webPortSave(port);
        Serial.printf("[cs] web port set to %u; restarting\n", (unsigned)port);
        lv_label_set_text(s_promptHint, "Restarting\xE2\x80\xA6");
        s_restart = true;
    } else {
        showPrompt();
    }
}

// The hold-Esc countdown: a small panel on the top layer, "Quit" over 3, 2, 1.
void showQuitCountdown(uint32_t now) {
    if (!s_esc.countdownVisible(now)) {
        if (s_quitBox) lv_obj_delete(s_quitBox);
        s_quitBox = s_quitText = nullptr;
        s_quitShownSec = -1;
        return;
    }
    if (!s_quitBox) {
        const Fonts F = fonts();
        s_quitBox = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(s_quitBox);
        lv_obj_remove_flag(s_quitBox, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(s_quitBox, 96, 72);
        lv_obj_center(s_quitBox);
        lv_obj_set_style_bg_color(s_quitBox, lv_color_hex(0x000000), 0);
        lv_obj_set_style_bg_opa(s_quitBox, LV_OPA_80, 0);
        lv_obj_set_style_border_color(s_quitBox, c565(kAccent), 0);
        lv_obj_set_style_border_width(s_quitBox, 2, 0);
        lv_obj_set_style_radius(s_quitBox, 8, 0);
        s_quitText = mkText(s_quitBox, F.body, lv_color_hex(kTextMain), "");
        lv_obj_set_style_text_align(s_quitText, LV_TEXT_ALIGN_CENTER, 0);
    }
    const int sec = s_esc.secondsLeft(now);
    if (sec != s_quitShownSec) {
        s_quitShownSec = sec;
        lv_label_set_text_fmt(s_quitText, "Quit\n%d", sec);
        lv_obj_center(s_quitText);
    }
}

// Keys taken here count as taps: they wake a dimmed screen before doing anything else.
// Esc goes through s_esc: a tap cancels the port prompt, a 3 s hold quits.
void handleKeys(uint32_t now) {
    CzKeyEvent k;
    while (!s_restart && czeroTakeKey(k)) {
        if (k.key == CZ_ESC) {
            s_esc.press(now);
            continue;
        }
        if (s_prompt.isOpen()) {
            if (const char c = promptChar(k)) promptKey(c, now);
            continue;
        }
        switch (k.key) {
        case CZ_NEXT: case CZ_ENTER: s_cycler.tap(now); break;
        case CZ_PREV: s_cycler.back(now); break;
        case CZ_P:
            s_cycler.wake(now);
            s_prompt.open(webPortLoad());
            showPrompt();
            break;
        default: break;
        }
    }
    switch (s_esc.update(now, czeroEscDown())) {
    case EscHold::TAP:
        if (s_prompt.isOpen()) promptKey(0x1b, now);
        else s_cycler.wake(now);
        break;
    case EscHold::QUIT:
        Serial.println("[cs] Esc held 3 s: quitting");
        s_quit = true;
        break;
    default: break;
    }
    showQuitCountdown(now);
}
#endif
}  // namespace

#if defined(DEVICE_CARDPUTER_ZERO)
bool displayQuitRequested() { return s_quit; }
bool displayRestartRequested() { return s_restart; }
#endif

bool displayLogoBox(uint16_t &w, uint16_t &h) {
    logoBox(w, h);
    return true;
}

void displayBegin() {
    char err[64] = "";
    if (!dhalBegin(err, sizeof err)) return fail(err);

    const size_t bufBytes = (size_t)kW * kBufLines * 2;   // RGB565
    s_buf1 = (uint8_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_buf2 = (uint8_t *)heap_caps_malloc(bufBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!s_buf1 || !s_buf2) {
        heap_caps_free(s_buf1);
        heap_caps_free(s_buf2);
        s_buf1 = s_buf2 = nullptr;
        return fail("no PSRAM for draw buffers");
    }
    // lv_init() hands LV_MEM_POOL_ALLOC's result to TLSF unchecked: check first.
    if (heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM) < LV_MEM_SIZE) return fail("no PSRAM for LVGL heap");

    lv_init();
    lv_tick_set_cb(tickMs);
    s_disp = lv_display_create(kW, kH);
    if (!s_disp) return fail("LVGL display allocation failed");
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(s_disp, flushCb);
    lv_display_set_buffers(s_disp, s_buf1, s_buf2, (uint32_t)bufBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);

    lv_indev_t *touch = lv_indev_create();
    if (touch) {
        lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(touch, touchReadCb);
        lv_indev_set_display(touch, s_disp);
    } else {
        Serial.printf("[cs] display: no LVGL input device; touch off\n");
    }

    computeLayout();
    buildMain();
    buildSplash();
    lv_screen_load(s_splash);
    lv_refr_now(s_disp);
    s_splashUntilMs = millis() + kSplashMs;
}

void displayUpdate(const DisplayStatus &st) {
    if (s_off) return;
    const uint32_t now = millis();
    if (!s_started) {
        if ((int32_t)(now - s_splashUntilMs) < 0) {
            lv_timer_handler();
            return;
        }
        endSplash();
        const Settings *s = st.settings;
        const CyclerConfig cfg = s ? CyclerConfig{s->displayPageSec, s->displayDimAfterSec, s->displayBrightness,
                                                  s->displayDimLevel}
                                   : CyclerConfig{30, 120, TFT_BRIGHTNESS_DEFAULT, 0};
        s_cycler.begin(cfg, now);
        s_started = true;
    }

    // tick() before lv_timer_handler(): tap() (from CLICKED, delivered inside
    // the handler) decides wake-vs-advance from the dim state tick() refreshes.
    s_cycler.tick(now, st.battState == BATT_EXTERNAL || st.battState == BATT_ABSENT);
    if (dhalWakePressed()) s_cycler.tap(now);   // a Wake button press counts as a tap
#if defined(DEVICE_CARDPUTER_ZERO)
    handleKeys(now);
#endif
    const uint8_t level = s_cycler.backlight();
    if (level != s_blLevel) {
        dhalBacklight(level);
        s_blLevel = level;
    }

    const int page = s_cycler.page();
    const bool pageChanged = page != s_shownPage;
    if (pageChanged) {
        for (int i = 0; i < kPageCount; i++) {
            setVisible(s_page[i], i == page);
            lv_obj_set_style_bg_color(s_dots[i], i == page ? c565(kAccent) : lv_color_hex(kTextDim), 0);
        }
        s_shownPage = page;
    }
    if (pageChanged || now - s_lastFillMs >= 1000) {
        s_lastFillMs = now;
        fillBar(st);
        fillFooter(st);
        if (page == 0) fillHealth(st);
        else if (page == 1) fillFeed(st);
        else if (page == 2) fillActivity(st);
        else fillRequests(st);
    }
    lv_timer_handler();
}
