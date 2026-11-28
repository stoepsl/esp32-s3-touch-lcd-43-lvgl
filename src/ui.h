/*
 * Demo-Oberfläche (LVGL v9) für das ESP32-S3-Touch-LCD-4.3.
 * Zeigt Button, Slider, Arc, Switch (Backlight) und Live-Touch-Koordinaten.
 */
#pragma once

class Display;
class GT911;

// Baut die Demo-UI auf dem aktiven Screen auf.
void build_demo_ui(Display *disp, GT911 *tp);

// Aktualisiert den Temperatur-Slider (Wert in °C, Anzeigebereich -20..+20 °C).
void ui_set_temperature(float temp_c);
