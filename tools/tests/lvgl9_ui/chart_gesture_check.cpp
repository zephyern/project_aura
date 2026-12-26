// SPDX-FileCopyrightText: 2026 Daniel
// SPDX-License-Identifier: GPL-3.0-or-later

// Drives a pointer on a real LVGL chart with the gesture events the sensor
// charts bind (src/ui/ChartGestures.h): a tap must reach only the tap
// handler (the "Hold chart to compare" hint) and a hold only the hold handler
// (opening the multi-sensor chart). Exits non-zero and says which on failure.
#include <lvgl.h>
#include <cstdio>
#include <vector>

#include "ui/ChartGestures.h"

namespace {

uint32_t g_now_ms = 0;
bool g_pressed = false;
int g_taps = 0;
int g_holds = 0;
int g_clicks = 0;

uint32_t tick() { return g_now_ms; }

void read_pointer(lv_indev_t *, lv_indev_data_t *data) {
    data->point.x = 100;
    data->point.y = 60;
    data->state = g_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void flush(lv_display_t *display, const lv_area_t *, uint8_t *) { lv_display_flush_ready(display); }

void on_tap(lv_event_t *) { ++g_taps; }
void on_hold(lv_event_t *) { ++g_holds; }
void on_click(lv_event_t *) { ++g_clicks; }

// Holds the pointer down for press_ms, then lifts it, reading every 5 ms.
void press_for(lv_indev_t *indev, uint32_t press_ms) {
    g_pressed = true;
    for (uint32_t t = 0; t <= press_ms; t += 5) {
        g_now_ms += 5;
        lv_indev_read(indev);
    }
    g_pressed = false;
    g_now_ms += 5;
    lv_indev_read(indev);
    g_now_ms += 500; // well apart, so the next press is not a double click
    lv_indev_read(indev);
}

bool expect(const char *what, int got, int want) {
    if (got == want) return true;
    std::fprintf(stderr, "FAIL %s: %d, expected %d\n", what, got, want);
    return false;
}

} // namespace

int main() {
    lv_init();
    lv_tick_set_cb(tick);
    std::vector<uint16_t> buffer(200 * 120);
    lv_display_t *display = lv_display_create(200, 120);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, buffer.data(), nullptr, buffer.size() * 2, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(display, flush);

    lv_obj_t *chart = lv_chart_create(lv_screen_active());
    lv_obj_set_size(chart, 200, 120);
    lv_obj_set_pos(chart, 0, 0);
    lv_obj_add_event_cb(chart, on_tap, ChartGestures::kTapEvent, nullptr);
    lv_obj_add_event_cb(chart, on_hold, ChartGestures::kHoldEvent, nullptr);
    lv_obj_add_event_cb(chart, on_click, LV_EVENT_CLICKED, nullptr);
    lv_obj_update_layout(chart);

    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_pointer);
    // The firmware keeps LVGL's default; set it here so the test states it.
    const uint32_t long_press_ms = LV_INDEV_DEF_LONG_PRESS_TIME;
    lv_indev_set_long_press_time(indev, static_cast<uint16_t>(long_press_ms));

    bool ok = true;
    press_for(indev, 100);
    ok &= expect("tap -> tap handler", g_taps, 1);
    ok &= expect("tap -> hold handler", g_holds, 0);

    press_for(indev, long_press_ms + 300);
    ok &= expect("hold -> hold handler", g_holds, 1);
    ok &= expect("hold -> tap handler (must stay 1)", g_taps, 1);
    // Why the tap uses SHORT_CLICKED: plain CLICKED also follows a hold.
    ok &= expect("CLICKED after tap and hold", g_clicks, 2);

    std::printf("%s: taps=%d holds=%d clicks=%d (long press %u ms)\n", ok ? "OK" : "FAILED", g_taps, g_holds,
                g_clicks, static_cast<unsigned>(long_press_ms));
    return ok ? 0 : 1;
}
