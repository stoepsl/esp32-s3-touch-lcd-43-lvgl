#include "ch422g.h"
#include "board_config.h"
#include <Wire.h>

CH422G expander;

bool CH422G::writeReg(uint8_t regAddr, uint8_t value)
{
    Wire.beginTransmission(regAddr);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool CH422G::begin()
{
    // WR_SET: IO_OE setzen -> alle IO-Pins sind Ausgänge
    if (!writeReg(CH422G_REG_WR_SET, 0x01)) {
        return false;
    }
    // WR_IO: alle Ausgänge auf high (Backlight an, Reset inaktiv, SD-CS inaktiv, ...)
    _out = 0xFF;
    return writeReg(CH422G_REG_WR_IO, _out);
}

bool CH422G::digitalWrite(uint8_t pin, uint8_t level)
{
    if (pin > 7) {
        return false;
    }
    if (level) {
        _out |= (1 << pin);
    } else {
        _out &= ~(1 << pin);
    }
    return writeReg(CH422G_REG_WR_IO, _out);
}
