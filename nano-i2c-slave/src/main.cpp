/*
 * Arduino Nano 33 BLE Sense als I2C-Slave (Adresse 0x08)
 *
 * Der onboard-Temperatursensor HTS221 sitzt am internen Sensor-Bus (Wire1),
 * der externe I2C-Bus auf A4(SDA)/A5(SCL) (Wire) ist frei fuer den Slave.
 *
 * Protokoll (Master = ESP32-S3-Display, Bus GPIO8/9):
 *   Master: requestFrom(0x08, 2)
 *   Slave:  antwortet mit 2 Bytes int16 little-endian = Temperatur * 10 (0,1 °C)
 *
 * Wiring zum Waveshare ESP32-S3-Touch-LCD-4.3:
 *   Nano A4 (SDA) -> GPIO8,  Nano A5 (SCL) -> GPIO9,  GND -> GND
 */
#include <Arduino.h>
#include <Wire.h>
#include <Arduino_HTS221.h>

#define I2C_SLAVE_ADDR 0x08

static volatile int16_t s_tempTenths = 0; // Temperatur in 0,1 °C
static bool s_htsOk = false;

// Master liest 2 Bytes: int16 little-endian, Wert = Temperatur * 10
static void onRequestHandler()
{
    uint16_t raw = (uint16_t)s_tempTenths;
    Wire.write((uint8_t)(raw & 0xFF));
    Wire.write((uint8_t)(raw >> 8));
}

// Master schreibt (Kommando-Byte) -> verwerfen
static void onReceiveHandler(int numBytes)
{
    (void)numBytes;
    while (Wire.available()) {
        (void)Wire.read();
    }
}

void setup()
{
    Serial.begin(115200);
    delay(300);
    Serial.println("\n=== Nano 33 BLE Sense: I2C-Slave (Temp) ===");

    s_htsOk = HTS.begin();
    Serial.println(s_htsOk ? "HTS221 OK (Wire1, interner Sensor-Bus)"
                           : "HTS221 nicht gefunden — Temperatur bleibt 0");

    Wire.begin(I2C_SLAVE_ADDR); // Slave-Modus auf A4/A5
    Wire.onRequest(onRequestHandler);
    Wire.onReceive(onReceiveHandler);
    Serial.println("I2C-Slave gestartet @ 0x08 (A4=SDA, A5=SCL)");
}

void loop()
{
    if (s_htsOk) {
        float t = HTS.readTemperature(); // °C
        s_tempTenths = (int16_t)lroundf(t * 10.0f);
        Serial.print("Temperatur: ");
        Serial.print(t, 1);
        Serial.print(" C (raw ");
        Serial.print(s_tempTenths);
        Serial.println(")");
    }
    delay(500);
}
