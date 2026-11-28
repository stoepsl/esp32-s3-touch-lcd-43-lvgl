/*
 * Display-Treiber für das 4.3" RGB-LCD (800x480, ST7262) des
 * Waveshare ESP32-S3-Touch-LCD-4.3.
 *
 * Der ESP32-S3 hat ein eigenes RGB-LCD-Peripheral (LTDC), daher wird das
 * Panel direkt über esp_lcd (IDF 5.x: esp_lcd_new_rgb_panel) angebunden.
 * Framebuffer liegen im PSRAM, Backlight/Reset laufen über den CH422G.
 */
#pragma once

#include <Arduino.h>
#include "board_config.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_lcd_panel_ops.h"

class CH422G;

class Display {
public:
    static constexpr int HOR_RES = LCD_HOR_RES;
    static constexpr int VER_RES = LCD_VER_RES;

    // LCD-Reset über Expander, RGB-Panel anlegen + initialisieren, Backlight an.
    bool begin(CH422G *exp);

    // Backlight über CH422G EXIO2 (DISP) schalten.
    void backlight(bool on);

    esp_lcd_panel_handle_t panel() const { return _panel; }

private:
    esp_lcd_panel_handle_t _panel = nullptr;
    CH422G *_exp = nullptr;
};

extern Display display;
