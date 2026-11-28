/*
 * Minimaler Treiber für den IO-Expander CH422G auf dem
 * Waveshare ESP32-S3-Touch-LCD-4.3 (I2C, SDA=8 / SCL=9).
 *
 * Protokoll (siehe CH422G-Datenblatt / Espressif esp_io_expander):
 *   - an 7-Bit-Adresse 0x24 (WR_SET) wird 0x01 geschrieben -> IO_OE=1, alle IO Ausgänge
 *   - an 7-Bit-Adresse 0x38 (WR_IO) wird das Ausgangspegel-Byte geschrieben (Bit n = IO n)
 */
#pragma once

#include <Arduino.h>

class CH422G {
public:
    // Initialisiert den Expander: alle IO als Ausgang, alle Ausgänge high.
    bool begin();

    // Setzt einen einzelnen Expander-Pin (0..7). Pin-Nummern siehe board_config.h.
    bool digitalWrite(uint8_t pin, uint8_t level);

    uint8_t outputState() const { return _out; }

private:
    bool writeReg(uint8_t regAddr, uint8_t value);
    uint8_t _out = 0xFF;
};

extern CH422G expander;
