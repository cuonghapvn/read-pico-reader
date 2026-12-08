/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 19: see weather_icons.h. */
#include "weather_icons.h"
#include "display.h"
#include "ui_kit.h"

static void line(uint8_t *fb, int x0, int y0, int x1, int y1, int w, uint8_t g) {
    for (int k = -(w / 2); k <= w / 2; ++k) {
        epd_draw_line(x0 + k, y0, x1 + k, y1, g, fb);
        if (k) epd_draw_line(x0, y0 + k, x1, y1 + k, g, fb);
    }
}
/* cloud centred at (cx, cy), width ~ 0.74 s; `grow` px fattens it (white halo behind a front cloud) */
static void cloud(uint8_t *fb, int cx, int cy, int s, int grow, uint8_t g) {
    epd_fill_circle(cx - s * 20 / 100, cy + s * 4 / 100, s * 15 / 100 + grow, g, fb);
    epd_fill_circle(cx - s * 2 / 100, cy - s * 6 / 100, s * 21 / 100 + grow, g, fb);
    epd_fill_circle(cx + s * 19 / 100, cy + s * 3 / 100, s * 16 / 100 + grow, g, fb);
    int h = s * 17 / 100 + grow;
    ui_fill_round_rect(fb, (EpdRect){cx - s * 33 / 100 - grow, cy + s * 4 / 100, s * 66 / 100 + 2 * grow, h}, h / 2, g);
}
static void sun(uint8_t *fb, int cx, int cy, int s, uint8_t g) {
    static const int dx[8] = {100, 71, 0, -71, -100, -71, 0, 71}, dy[8] = {0, 71, 100, 71, 0, -71, -100, -71};
    epd_fill_circle(cx, cy, s * 19 / 100, g, fb);
    for (int i = 0; i < 8; ++i) line(fb, cx + dx[i] * s * 29 / 10000, cy + dy[i] * s * 29 / 10000, cx + dx[i] * s * 44 / 10000, cy + dy[i] * s * 44 / 10000, 3, g);
}
void weather_icon_draw(uint8_t *fb, int cx, int cy, int s, wx_icon_t icon, uint8_t g) {
    switch (icon) {
    case WX_ICON_SUN: sun(fb, cx, cy, s, g); break;
    case WX_ICON_PARTLY:
        sun(fb, cx + s * 12 / 100, cy - s * 12 / 100, s * 80 / 100, g);
        cloud(fb, cx - s * 4 / 100, cy + s * 12 / 100, s * 90 / 100, s / 28 + 1, 0xFF);
        cloud(fb, cx - s * 4 / 100, cy + s * 12 / 100, s * 90 / 100, 0, g);
        break;
    case WX_ICON_CLOUD: cloud(fb, cx, cy, s, 0, g); break;
    case WX_ICON_FOG:
        cloud(fb, cx, cy - s * 14 / 100, s * 85 / 100, 0, g);
        for (int i = 0; i < 3; ++i) line(fb, cx - s * (30 - i * 6) / 100, cy + s * (16 + i * 11) / 100, cx + s * (30 - i * 3) / 100, cy + s * (16 + i * 11) / 100, 3, g);
        break;
    case WX_ICON_DRIZZLE:
        cloud(fb, cx, cy - s * 12 / 100, s * 90 / 100, 0, g);
        for (int i = 0; i < 6; ++i) epd_fill_circle(cx - s * 20 / 100 + (i % 3) * s * 20 / 100 + (i / 3) * s * 10 / 100, cy + s * (24 + (i / 3) * 14) / 100, s / 30 + 2, g, fb);
        break;
    case WX_ICON_RAIN:
        cloud(fb, cx, cy - s * 12 / 100, s * 90 / 100, 0, g);
        for (int i = 0; i < 4; ++i) line(fb, cx - s * 24 / 100 + i * s * 16 / 100, cy + s * 20 / 100, cx - s * 30 / 100 + i * s * 16 / 100, cy + s * 38 / 100, 3, g);
        break;
    case WX_ICON_SNOW:
        cloud(fb, cx, cy - s * 12 / 100, s * 90 / 100, 0, g);
        for (int i = 0; i < 5; ++i) epd_fill_circle(cx - s * 24 / 100 + i * s * 12 / 100, cy + s * (24 + (i % 2) * 14) / 100, s / 22 + 2, g, fb);
        break;
    case WX_ICON_THUNDER:
        cloud(fb, cx, cy - s * 12 / 100, s * 90 / 100, 0, g);
        line(fb, cx + s * 6 / 100, cy + s * 12 / 100, cx - s * 8 / 100, cy + s * 30 / 100, 4, g);
        line(fb, cx - s * 8 / 100, cy + s * 30 / 100, cx + s * 4 / 100, cy + s * 30 / 100, 4, g);
        line(fb, cx + s * 4 / 100, cy + s * 30 / 100, cx - s * 10 / 100, cy + s * 48 / 100, 4, g);
        break;
    default: break;
    }
}
