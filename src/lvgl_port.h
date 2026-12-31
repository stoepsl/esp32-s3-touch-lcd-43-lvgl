/*
 * LVGL-Portierung (LVGL v9) für das Waveshare ESP32-S3-Touch-LCD-4.3.
 *
 * Display: esp_lcd RGB-Panel, Flush per esp_lcd_panel_draw_bitmap()
 *          mit 2 Partial-Puffern (je 800x40 Pixel) im PSRAM.
 * Touch:   GT911, Polling im LVGL-Indev-Read-Callback.
 * Tick:    lv_tick_inc() über Arduino millis() in lvgl_port_task().
 */
#pragma once

#include <Arduino.h>
#include "esp_lcd_panel_ops.h"
#include "lvgl.h"

class GT911;

// letzter Touch-Punkt (wird im Indev-Read-Callback aktualisiert, gleicher Task-Kontext)
struct TouchPoint {
    int16_t x = -1;
    int16_t y = -1;
    bool pressed = false;
};
extern TouchPoint g_touch_point;

// Zeitpunkt (millis()) des letzten Touchs — wird im Indev-Read-Callback
// aktualisiert. Dient dem Inaktivitäts-Timer für den Display-Deep-Sleep
// (ausgewertet in main.cpp).
extern uint32_t g_last_touch_ms;

// Initialisiert LVGL, Display-Treiber und Touch-Indev.
bool lvgl_port_init(esp_lcd_panel_handle_t panel, GT911 *tp);

// In loop() aufrufen: aktualisiert Tick und ruft lv_timer_handler() auf.
void lvgl_port_task();
