#include "storage.h"
#include <Arduino.h>
#include <Preferences.h>

// NVS-Namespace für die Lage-Kalibrierung (max. 15 Zeichen)
#define STORAGE_NAMESPACE "lage"
#define KEY_ROLL_OFFSET  "roll_off"
#define KEY_PITCH_OFFSET "pitch_off"

static Preferences s_prefs;
static bool s_ok = false;

void storage_init()
{
    s_ok = s_prefs.begin(STORAGE_NAMESPACE, false); // read-write
    if (!s_ok) {
        Serial.println("NVS: Preferences.begin fehlgeschlagen");
    }
}

bool storage_load_calibration(float *roll_offset, float *pitch_offset)
{
    if (!s_ok) return false;
    bool present = s_prefs.isKey(KEY_ROLL_OFFSET);
    *roll_offset = s_prefs.getFloat(KEY_ROLL_OFFSET, 0.0f);
    *pitch_offset = s_prefs.getFloat(KEY_PITCH_OFFSET, 0.0f);
    return present;
}

void storage_save_calibration(float roll_offset, float pitch_offset)
{
    if (!s_ok) return;
    s_prefs.putFloat(KEY_ROLL_OFFSET, roll_offset);
    s_prefs.putFloat(KEY_PITCH_OFFSET, pitch_offset);
}

void storage_erase_calibration()
{
    if (!s_ok) return;
    s_prefs.clear();
}
