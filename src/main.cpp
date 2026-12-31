/*
 * LVGL-Demo für das Waveshare ESP32-S3-Touch-LCD-4.3 (SKU 25948)
 *
 * Hardware-Initialisierung:
 *   1. I2C-Bus (GPIO8/9) für IO-Expander CH422G und Touch GT911
 *   2. CH422G: alle IO Ausgänge, Backlight an
 *   3. LCD: RGB-Panel 800x480 über esp_lcd (Framebuffer im PSRAM)
 *   4. GT911: Reset-Sequenz, dann Touch bereit
 *   5. LVGL v9: Display + Touch-Indev, Demo-UI
 *
 * Flashen: PlatformIO (esp32-s3-devkitc-1, 16MB Flash, OPI-PSRAM)
 *   pio run -t upload   und   pio device monitor
 */
#include <Arduino.h>
#include <Wire.h>

#include "board_config.h"
#include "ch422g.h"
#include "display.h"
#include "gt911.h"
#include "lvgl_port.h"
#include "storage.h"
#include "ui.h"

#include <esp_sleep.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>

// Abbildung der Nano-Neigung (X-Achse) auf den Tank: 0,5 bedeutet
// 30° physische Neigung des Nano = 15° Tank-Neigung (Maximum, siehe ui.cpp).
#define NANO_ROLL_TO_TANK 0.5f

// ---------- Display-Schlaf: Deep Sleep nach Inaktivität ----------
// Nach DISPLAY_SLEEP_MS ohne Touch geht der ESP32 in den Deep Sleep.
// Wake-Quelle ist der Touch-INT des GT911 (GPIO4, RTC-fähig, active low)
// über EXT0 — ein Touch weckt das Board wieder auf. Beim Aufwachen startet
// die Firmware neu (setup()), die Display-Initialisierung dauert ein paar
// Sekunden. Der CH422G bleibt im Deep Sleep bestromt und hält EXIO2 low,
// damit bleiben Backlight aus und ST7262 im Standby.
// Zum Testen per Build-Flag überschreibbar: -DDISPLAY_SLEEP_MS=30000
#ifndef DISPLAY_SLEEP_MS
#define DISPLAY_SLEEP_MS (10UL * 60UL * 1000UL)   // 10 Minuten
#endif

// ---------- Nullpunkt-Kalibrierung (persistent im NVS/Flash) ----------
// Die Offsets werden von den Rohwerten abgezogen, bevor sie an Tank und
// Chassis gehen. Gespeichert wird nur bei Button-Druck (Flash-Schonung).
static float g_roll_offset = 0.0f;
static float g_pitch_offset = 0.0f;
// EMA über die Rohwerte für eine stabile Kalibrierungs-Erfassung (~0,3 s)
static float g_calib_avg_roll = 0.0f;
static float g_calib_avg_pitch = 0.0f;
static bool g_calib_avg_init = false;

// Callback des UI-Buttons "Nullpunkt setzen": aktuellen Lage-Mittelwert
// als neuen Nullpunkt speichern.
static void on_calibrate_clicked()
{
    g_roll_offset = g_calib_avg_roll;
    g_pitch_offset = g_calib_avg_pitch;
    storage_save_calibration(g_roll_offset, g_pitch_offset);
    Serial.printf("Nullpunkt gespeichert: roll=%.2f pitch=%.2f\n",
                  g_roll_offset, g_pitch_offset);
}

// Scannt den I2C-Bus und gibt alle gefundenen 7-Bit-Adressen aus (Diagnose).
static void i2c_scan()
{
    Serial.println("I2C-Scan (0x03..0x77):");
    int found = 0;
    for (uint8_t addr = 0x03; addr <= 0x77; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) {
            Serial.printf("  gefunden: 0x%02X\n", addr);
            found++;
        }
    }
    if (!found) {
        Serial.println("  keine I2C-Teilnehmer gefunden!");
    }
}

// Schaltet das Display ab und legt den ESP32 in den Deep Sleep.
// Auf geweckt wird durch einen Touch (INT des GT911 zieht GPIO4 low).
static void enter_deep_sleep()
{
    // Offenen Touch-Status beim GT911 löschen, damit INT (GPIO4) wieder
    // high ist — eine lowliegende Wake-Quelle würde sonst sofort erneut
    // auslösen und das Board in einer Boot-Schleife landen.
    uint16_t x = 0, y = 0;
    touch.read(x, y);
    delay(30);
    if (digitalRead(TOUCH_INT_PIN) == LOW) {
        // Doch noch Aktivität (Finger liegt auf) — Schlaf verschieben.
        g_last_touch_ms = millis();
        return;
    }

    Serial.printf("Keine Touch-Eingabe seit %lu s -> Deep Sleep (Aufwachen per Touch)\n",
                  (unsigned long)(DISPLAY_SLEEP_MS / 1000UL));
    Serial.flush();

    display.backlight(false);   // EXIO2 low: Backlight aus, ST7262 in Standby

    // RTC-Pullup für die Sleep-Phase (digitale Pullups gehen im Deep Sleep
    // verloren); der GT911 treibt INT im Ruhezustand selbst auf high.
    rtc_gpio_pullup_en((gpio_num_t)TOUCH_INT_PIN);
    esp_sleep_enable_ext0_wakeup((gpio_num_t)TOUCH_INT_PIN, 0);  // 0 = Wake bei low
    esp_deep_sleep_start();
}

void setup()
{
    Serial.begin(115200);
    delay(300);
    Serial.println("\n=== ESP32-S3-Touch-LCD-4.3 LVGL Demo ===");

    // Wake-Ursache melden (nach Deep Sleep per Touch: EXT0)
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
        Serial.println("Aufgewacht per Touch-INT (EXT0)");
    }

    // PSRAM-Check (Board hat 8 MB OPI-PSRAM — ohne PSRAM schlägt die Puffer-Allokation fehl)
    Serial.printf("PSRAM: %lu Bytes, Flash: %lu Bytes, Heap frei: %lu Bytes\n",
                  (unsigned long)ESP.getPsramSize(), (unsigned long)ESP.getFlashChipSize(), (unsigned long)ESP.getFreeHeap());

    // 1. I2C für CH422G + GT911
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
    Wire.setClock(I2C_CLK_HZ);

    // 2. IO-Expander (Backlight, Resets, ...)
    if (!expander.begin()) {
        Serial.println("CH422G nicht erreichbar! (erwartet: Register-Adressen 0x24/0x38)");
        i2c_scan();
    } else {
        Serial.println("CH422G OK (alle IO Ausgänge, Pegel high)");
    }

    // 3. Display (macht LCD-Reset + Backlight an)
    if (!display.begin(&expander)) {
        Serial.println("LCD-Init fehlgeschlagen!");
        return;
    }

    // 4. Touch
    touch.begin(&expander);

    // 5. LVGL + UI
    if (!lvgl_port_init(display.panel(), &touch)) {
        return;
    }
    build_demo_ui(&display, &touch);

    // 6. Persistente Kalibrierung laden + Button-Callback registrieren
    storage_init();
    float ro = 0.0f, po = 0.0f;
    if (storage_load_calibration(&ro, &po)) {
        g_roll_offset = ro;
        g_pitch_offset = po;
        Serial.printf("Kalibrierung geladen: roll=%.2f pitch=%.2f\n", ro, po);
    } else {
        Serial.println("Keine Kalibrierung gespeichert (Offset 0/0)");
    }
    ui_set_calibrate_callback(on_calibrate_clicked);

    // Inaktivitäts-Timer für den Display-Deep-Sleep ab Boot starten
    g_last_touch_ms = millis();

    Serial.println("Setup fertig.");
}

void loop()
{
    lvgl_port_task();
    ui_task();   // Tick der EEZ-Studio-GUI (src/eez_ui)

    // Nano 33 BLE (I2C-Slave 0x08) pollen: Temperatur, LED und Neigungswinkel
    // der X-/Y-Achse. Protokoll: 7 Bytes (int16 LE Temp*10, 1 Byte LED,
    // int16 LE Roll*10, int16 LE Pitch*10 in 0,1°). Ältere Slave-Firmware
    // liefert nur 3 oder 5 Bytes — dann läuft der Tank im Demo-Modus bzw.
    // das Chassis ohne Pitch (nur Links/Rechts).
    static uint32_t lastPoll = 0;
    static uint32_t lastPrint = 0;
    static int16_t lastTempRaw = 0x7FFF;
    if (millis() - lastPoll >= 50) {
        lastPoll = millis();
        uint8_t n = Wire.requestFrom(NANO_I2C_ADDR, (uint8_t)7);
        if (n >= 3) {
            uint8_t lo = Wire.read();
            uint8_t hi = Wire.read();
            uint8_t led = Wire.read();
            int16_t raw = (int16_t)((uint16_t)lo | ((uint16_t)hi << 8));
            if (raw != lastTempRaw) {
                lastTempRaw = raw;
                ui_set_temperature(raw / 10.0f);
            }
            float rollDeg = 0.0f, pitchDeg = 0.0f;
            bool haveRoll = false, havePitch = false;
            if (n >= 5) {
                uint8_t rlo = Wire.read();
                uint8_t rhi = Wire.read();
                int16_t rraw = (int16_t)((uint16_t)rlo | ((uint16_t)rhi << 8));
                rollDeg = rraw / 10.0f;
                haveRoll = true;
            }
            if (n >= 7) {
                uint8_t plo = Wire.read();
                uint8_t phi = Wire.read();
                int16_t praw = (int16_t)((uint16_t)plo | ((uint16_t)phi << 8));
                pitchDeg = praw / 10.0f;
                havePitch = true;
            }
            if (haveRoll) {
                // Rohwerte für die Kalibrierungs-Erfassung mitteln (EMA)
                if (!g_calib_avg_init) {
                    g_calib_avg_roll = rollDeg;
                    g_calib_avg_pitch = pitchDeg;
                    g_calib_avg_init = true;
                } else {
                    g_calib_avg_roll += (rollDeg - g_calib_avg_roll) * 0.15f;
                    g_calib_avg_pitch += (pitchDeg - g_calib_avg_pitch) * 0.15f;
                }
                // Kalibrier-Offsets abziehen, dann an Tank und Chassis geben
                float corr_roll = rollDeg - g_roll_offset;
                float corr_pitch = pitchDeg - g_pitch_offset;
                // X-Achse des Nano auf die Tank-Neigung abbilden (der erste
                // Aufruf beendet den Demo-Modus des Tanks)
                ui_set_tank_motion(corr_roll * NANO_ROLL_TO_TANK, 0.0f);
                // Chassis auf dem Tab "Lage": physikalische Grade (korrigiert),
                // Farb-Schwellen dort beziehen sich auf reale Neigung
                ui_set_attitude(corr_roll, corr_pitch);
            }
            if (millis() - lastPrint >= 500) {
                lastPrint = millis();
                Serial.printf("Nano 0x%02X: Temp %.1f C, LED %s, Neigung X %.1f °, Y %.1f °%s%s\n",
                              NANO_I2C_ADDR, raw / 10.0f, led ? "an" : "aus",
                              rollDeg, pitchDeg,
                              haveRoll ? "" : " (nur 3 Bytes — alte Slave-Firmware?)",
                              havePitch ? "" : " (kein Pitch — Slave < 7 Bytes)");
            }
        } else if (millis() - lastPrint >= 500) {
            lastPrint = millis();
            Serial.printf("Nano 0x%02X: keine Antwort auf requestFrom\n", NANO_I2C_ADDR);
        }
    }

    // Inaktivitäts-Timer: nach DISPLAY_SLEEP_MS ohne Touch in den Deep Sleep
    if (millis() - g_last_touch_ms >= DISPLAY_SLEEP_MS) {
        enter_deep_sleep();
    }

    delay(2);
}
