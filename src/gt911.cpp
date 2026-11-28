#include "gt911.h"
#include "ch422g.h"
#include "board_config.h"
#include <Wire.h>

GT911 touch;

bool GT911::writeReg(uint16_t reg, uint8_t value)
{
    Wire.beginTransmission(_addr);
    Wire.write((uint8_t)(reg >> 8));
    Wire.write((uint8_t)(reg & 0xFF));
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool GT911::readRegs(uint16_t reg, uint8_t *buf, size_t len)
{
    Wire.beginTransmission(_addr);
    Wire.write((uint8_t)(reg >> 8));
    Wire.write((uint8_t)(reg & 0xFF));
    if (Wire.endTransmission(false) != 0) {  // repeated start
        return false;
    }
    size_t got = Wire.requestFrom(_addr, (uint8_t)len);
    if (got != len) {
        return false;
    }
    for (size_t i = 0; i < len; i++) {
        buf[i] = Wire.read();
    }
    return true;
}

bool GT911::probe(uint8_t addr)
{
    uint8_t old = _addr;
    _addr = addr;
    uint8_t id[4] = {0};
    bool ok = readRegs(REG_PRODUCT_ID, id, sizeof(id));
    _addr = old;
    // Produkt-ID muss "911" sein
    return ok && id[0] == '9' && id[1] == '1' && id[2] == '1';
}

bool GT911::begin(CH422G *exp)
{
    // Reset-Sequenz laut Waveshare-Board-Config:
    // INT (GPIO4) low ziehen, dann TP_RST (EXIO1) low/high -> GT911 bootet mit Adresse 0x5D
    pinMode(TOUCH_INT_PIN, OUTPUT);
    digitalWrite(TOUCH_INT_PIN, LOW);
    delay(10);

    exp->digitalWrite(CH422G_PIN_TP_RST, LOW);
    delay(100);
    exp->digitalWrite(CH422G_PIN_TP_RST, HIGH);
    delay(200);

    pinMode(TOUCH_INT_PIN, INPUT_PULLUP);  // INT zurück auf Eingang (active low)

    if (probe(GT911_ADDR_MAIN)) {
        _addr = GT911_ADDR_MAIN;
    } else if (probe(GT911_ADDR_BACKUP)) {
        _addr = GT911_ADDR_BACKUP;
    } else {
        Serial.println("GT911: nicht gefunden!");
        return false;
    }

    uint8_t id[4] = {0};
    readRegs(REG_PRODUCT_ID, id, sizeof(id));
    Serial.printf("GT911 gefunden @ 0x%02X, Produkt-ID '%c%c%c'\n", _addr, id[0], id[1], id[2]);

#ifdef TOUCH_DEBUG
    // Config-Register dumpen (in <=32-Byte-Häppchen, Wire-Puffer ist 128 B):
    // Version (0x8047), Auflösung (0x8048..0x804B), Touch-Anzahl (0x804C),
    // Module-Switches, Checksumme (0x80FF), Config-Fresh (0x8100)
    uint8_t cfgAll[0xB9] = {0};
    bool ok = true;
    for (uint16_t off = 0; off < sizeof(cfgAll); off += 32) {
        uint8_t chunk[32] = {0};
        size_t n = sizeof(cfgAll) - off < 32 ? sizeof(cfgAll) - off : 32;
        if (!readRegs(0x8047 + off, chunk, n)) { ok = false; break; }
        memcpy(cfgAll + off, chunk, n);
    }
    if (ok) {
        uint8_t sum = 0;
        for (int i = 0; i < (int)sizeof(cfgAll) - 1; i++) sum += cfgAll[i];
        uint8_t chk = 0, fresh = 0;
        readRegs(0x80FF, &chk, 1);
        readRegs(0x8100, &fresh, 1);
        Serial.printf("[GT911] cfg version=0x%02X Xmax=%u Ymax=%u touches=%u modsw1=0x%02X modsw2=0x%02X chk reg=0x%02X calc=0x%02X (%s) fresh=0x%02X\n",
                      cfgAll[0], cfgAll[1] | (cfgAll[2] << 8), cfgAll[3] | (cfgAll[4] << 8),
                      cfgAll[5], cfgAll[6], cfgAll[7], chk, (uint8_t)(-sum),
                      (chk == (uint8_t)(-sum)) ? "OK" : "BAD", fresh);
    } else {
        Serial.println("[GT911] config read FAILED");
    }
    uint8_t st = 0;
    readRegs(REG_TOUCH_STATUS, &st, 1);
    Serial.printf("[GT911] status now=0x%02X\n", st);
#endif
    return true;
}

bool GT911::read(uint16_t &x, uint16_t &y)
{
    uint8_t status = 0;
    if (!readRegs(REG_TOUCH_STATUS, &status, 1)) {
        return false;
    }
    uint8_t points = status & 0x0F;
    bool valid = (status & 0x80) && points >= 1 && points <= 5;

    if (valid) {
        // Punktdaten ab 0x814F lesen; laut esp_lcd_touch_gt911 / bb_captouch liegen
        // x in den Bytes 1..2, y in den Bytes 3..4 (Register 0x8150..0x8153)
        uint8_t p[8] = {0};
        if (readRegs(REG_POINT_1, p, sizeof(p))) {
            x = (uint16_t)p[1] | ((uint16_t)p[2] << 8);
            y = (uint16_t)p[3] | ((uint16_t)p[4] << 8);
#ifdef TOUCH_DEBUG
            Serial.printf("[GT911] pt x=%u y=%u raw: %02X %02X %02X %02X %02X %02X %02X %02X\n",
                          x, y, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
#endif
        } else {
            valid = false;
        }
    }

    // Status IMMER löschen (0x814E = 0x00) — sonst bleibt INT low und der Chip
    // meldet keine neuen Touch-Punkte mehr (Verhalten wie esp_lcd_touch_gt911)
    writeReg(REG_TOUCH_STATUS, 0x00);

#ifdef TOUCH_DEBUG
    static int lastInt = -1;
    int intNow = digitalRead(TOUCH_INT_PIN);
    if (intNow != lastInt) {
        Serial.printf("[GT911] INT %d->%d\n", lastInt, intNow);
        lastInt = intNow;
    }
#endif
    return valid;
}
