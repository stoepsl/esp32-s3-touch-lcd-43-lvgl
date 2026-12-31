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

// Aktualisiert Temperatur-Slider und -Label (Wert in °C, Bereich -20..+40 °C).
void ui_set_temperature(float temp_c);

// Wassertank (Tab "Tank", code-erzeugt in ui.cpp):
// Füllstand in % (0..100) setzen — später aus den realen Daten des Arduino.
void ui_set_tank_level(float percent);

// Lagedaten des Arduino: Roll-Winkel in Grad steuert das Schwappen der
// Wasseroberfläche (+ = rechts tiefer, auf ±15° begrenzt). Der erste Aufruf
// deaktiviert die Demo-Animation. pitch_deg ist reserviert (2D-Seitenansicht
// zeigt nur eine Kippachse). Kleine Änderungen werden über eine
// einstellbare Tote Zone als Ruhe interpretiert — ohne Lageänderung ruht
// das Wasser nach einer Nachschwingzeit (TANK_REST_HOLD_MS) vollständig
// (keine Wellen, kein Neuzeichnen). Jeder akzeptierte Impuls regt zusätzlich
// einen Wellen-Kick an, sodass schon kleine Bewegungen starke Wellen
// erzeugen (TANK_WAVE_KICK_MIN/TANK_WAVE_KICK_GAIN in ui.cpp).
void ui_set_tank_motion(float roll_deg, float pitch_deg);

// Fahrzeuglage (Tab "Lage", Chassis-Draufsicht): Roll/Pitch in Grad
// (physikalisch, unskaliert). Steuert die Radfarben (grün ~0°, gelb ~3°,
// rot ab 6° je Ecke) und den Hinweis, welche Seite angehoben werden muss.
// Vorzeichen: roll > 0 = rechts unten, pitch > 0 = vorne unten.
void ui_set_attitude(float roll_deg, float pitch_deg);

// Registriert den Callback für den Button "Nullpunkt setzen" auf dem Tab
// "Lage" (wird bei Klick aufgerufen; speichert typischerweise die
// Kalibrierung persistent im Flash).
void ui_set_calibrate_callback(void (*cb)(void));

// In loop() aufrufen: Tick des EEZ-generierten Codes (ui_tick()).
void ui_task();
