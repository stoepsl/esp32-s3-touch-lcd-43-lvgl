/*
 * Board-Konfiguration für Waveshare ESP32-S3-Touch-LCD-4.3 (SKU 25948)
 *
 * Alle Pin-/Timing-Angaben basieren auf dem offiziellen Waveshare-Wiki
 * (https://www.waveshare.com/wiki/ESP32-S3-Touch-LCD-4.3) und dem
 * offiziellen Demo-Paket (ESP32-S3-Touch-LCD-4.3-Demo.zip).
 *
 * Modul: ESP32-S3-WROOM-1-N16R8 (16 MB Flash, 8 MB OPI-PSRAM)
 * Display: 4.3" IPS, 800x480, 65k Farben, RGB-Interface (LTDC), Controller ST7262
 * Touch:   kapazitiv, GT911 über I2C, 5-Punkt, IRQ
 * IO-Expander: CH422G über I2C (Backlight, Touch-Reset, LCD-Reset, SD-CS, USB_SEL)
 */
#pragma once

// ---------------- I2C-Bus (Touch GT911 + IO-Expander CH422G + Nano 33 BLE) ----------------
#define I2C_SDA_PIN        8
#define I2C_SCL_PIN        9
#define I2C_CLK_HZ         400000

// Arduino Nano 33 BLE Sense als I2C-Slave am selben Bus.
// Antwortet auf requestFrom(0x08, 3) mit 3 Bytes:
//   [0..1] int16 little-endian = Temperatur * 10 (0,1 °C), [2] = LED-Zustand (0/1)
#define NANO_I2C_ADDR      0x08
// Kommando-Bytes an den Nano (Write): 0x01 = LED (LED_BUILTIN) umschalten
#define NANO_CMD_TOGGLE_LED 0x01

// ---------------- LCD (RGB-Interface, 16 Bit RGB565) ----------------
#define LCD_HOR_RES        800
#define LCD_VER_RES        480

#define LCD_PIN_PCLK       7
#define LCD_PIN_HSYNC      46
#define LCD_PIN_VSYNC      3
#define LCD_PIN_DE         5
// DISP (Backlight-Enable) hängt am IO-Expander, nicht an einem GPIO

// RGB-Datenleitungen D0..D15 (D0..D4 = B3..B7, D5..D10 = G2..G7, D11..D15 = R3..R7)
#define LCD_PIN_DATA0      14
#define LCD_PIN_DATA1      38
#define LCD_PIN_DATA2      18
#define LCD_PIN_DATA3      17
#define LCD_PIN_DATA4      10
#define LCD_PIN_DATA5      39
#define LCD_PIN_DATA6      0
#define LCD_PIN_DATA7      45
#define LCD_PIN_DATA8      48
#define LCD_PIN_DATA9      47
#define LCD_PIN_DATA10     21
#define LCD_PIN_DATA11     1
#define LCD_PIN_DATA12     2
#define LCD_PIN_DATA13     42
#define LCD_PIN_DATA14     41
#define LCD_PIN_DATA15     40

// Timing des Panels (offizielles Waveshare-Board-Config)
#define LCD_PCLK_HZ        16000000
#define LCD_HSYNC_PULSE    4
#define LCD_HSYNC_BACK     8
#define LCD_HSYNC_FRONT    8
#define LCD_VSYNC_PULSE    4
#define LCD_VSYNC_BACK     8
#define LCD_VSYNC_FRONT    8
#define LCD_PCLK_ACTIVE_NEG 1   // Daten bei fallender PCLK-Flanke

// ---------------- Touch (GT911) ----------------
#define TOUCH_INT_PIN      4    // TP_IRQ, active low
#define GT911_ADDR_MAIN    0x5D
#define GT911_ADDR_BACKUP  0x14

// ---------------- IO-Expander CH422G (I2C) ----------------
// 7-Bit-I2C-Adressen der Registerbänke des CH422G (A2A1A0 = 000 auf dem Board)
#define CH422G_REG_WR_SET  0x24  // Konfiguration (Bit0 IO_OE = alle IO Ausgänge)
#define CH422G_REG_WR_IO   0x38  // Ausgangspegel IO0..IO7
// Pin-Nummern (Bit-Positionen im WR_IO-Register)
#define CH422G_PIN_TP_RST  1     // EXIO1: Touch-Reset
#define CH422G_PIN_LCD_BL  2     // EXIO2: DISP / Backlight (high = an)
#define CH422G_PIN_LCD_RST 3     // EXIO3: LCD-Reset
#define CH422G_PIN_SD_CS   4     // EXIO4: SD-Karten-CS
#define CH422G_PIN_USB_SEL 5     // EXIO5: USB/CAN-Umschaltung (low = USB)
