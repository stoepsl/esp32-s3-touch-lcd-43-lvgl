/*
 * App-Glue zwischen der EEZ-Studio-GUI (src/eez_ui, von EEZ Studio generiert)
 * und der Firmware. Die Widgets selbst liegen in der .eez-project-Datei
 * (esp32-s3-touch-lcd-43-gui.eez-project) und werden in EEZ Studio bearbeitet.
 */
#pragma once

class Display;
class GT911;

// Baut die UI auf (ruft ui_init() des EEZ-generierten Codes in src/eez_ui)
// und verdrahtet die Events an den generierten Objekten (objects.*).
void build_demo_ui(Display *disp, GT911 *tp);

// Aktualisiert den Temperatur-Slider (Wert in °C, Anzeigebereich -20..+40 °C).
void ui_set_temperature(float temp_c);

// In loop() aufrufen: Tick des EEZ-generierten Codes (ui_tick()).
void ui_task();
