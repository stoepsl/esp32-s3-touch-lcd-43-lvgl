/*
 * Minimaler Treiber für den kapazitiven Touch-Controller GT911
 * (I2C, SDA=8 / SCL=9, IRQ=GPIO4, Reset über CH422G EXIO1).
 *
 * Register (siehe GT911-Datenblatt):
 *   0x8140  Product-ID ("911")
 *   0x814E  Touch-Status: Bit7 = Daten gültig, Bit3..0 = Anzahl Touch-Punkte
 *   0x814F  Punkt 1: x[15:0], y[15:0], size[15:0] (je 8 Bytes pro Punkt)
 */
#pragma once

#include <Arduino.h>

class CH422G;

class GT911 {
public:
    // Reset-Sequenz + Adress-Probe (0x5D, fallback 0x14). Muss nach CH422G::begin() laufen.
    bool begin(CH422G *exp);

    // Liest Punkt 1. Rückgabe true, wenn gerade berührt (x/y gültig).
    bool read(uint16_t &x, uint16_t &y);

    uint8_t address() const { return _addr; }

private:
    bool probe(uint8_t addr);
    bool writeReg(uint16_t reg, uint8_t value);
    bool readRegs(uint16_t reg, uint8_t *buf, size_t len);

    uint8_t _addr = GT911_ADDR_MAIN_DEFAULT;
    static constexpr uint8_t GT911_ADDR_MAIN_DEFAULT = 0x5D;

    static constexpr uint16_t REG_PRODUCT_ID = 0x8140;
    static constexpr uint16_t REG_TOUCH_STATUS = 0x814E;
    static constexpr uint16_t REG_POINT_1 = 0x814F;
};

extern GT911 touch;
