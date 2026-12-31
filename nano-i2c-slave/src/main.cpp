/*
 * Arduino Nano 33 BLE Sense als I2C-Slave (Adresse 0x08)
 *
 * Sensoren am internen Sensor-Bus (Wire1): HTS221 Temperatur und
 * LSM9DS1 IMU (Beschleunigung/Lage). Der externe I2C-Bus auf A4(SDA)/A5(SCL)
 * (Wire) ist frei fuer den Slave.
 *
 * Protokoll (Master = ESP32-S3-Display, Bus GPIO8/9):
 *   Master: requestFrom(0x08, 7)
 *   Slave:  7 Bytes:
 *     int16 little-endian Temperatur * 10 (0,1 °C)
 *     1 Byte  LED-Zustand (0/1)
 *     int16 little-endian Neigungswinkel der X-Achse * 10 (0,1 °)
 *           + = +X-Seite des Nano zeigt nach unten, berechnet als atan2(-ax, az)
 *     int16 little-endian Neigungswinkel der Y-Achse * 10 (0,1 °)
 *           + = +Y-Seite des Nano zeigt nach unten, berechnet als atan2(-ay, az)
 *           (in Ruhe flach liegend: ax≈ay≈0, az≈+1 g → 0°)
 *   Master: write(0x01) = Kommando TOGGLE_LED
 *   Abwaertskompatibel: ein Master, der nur 3 oder 5 Bytes anfordert, bekommt
 *   Temperatur + LED bzw. zusaetzlich Roll wie bisher.
 *
 * Wiring zum Waveshare ESP32-S3-Touch-LCD-4.3:
 *   Nano A4 (SDA) -> GPIO8,  Nano A5 (SCL) -> GPIO9,  GND -> GND
 */
#include <Arduino.h>
#include <Wire.h>
#include <Arduino_HTS221.h>
#include <Arduino_LSM9DS1.h>

#define I2C_SLAVE_ADDR 0x08

static volatile int16_t s_tempTenths = 0; // Temperatur in 0,1 °C
static volatile int16_t s_rollTenths = 0; // Neigung X-Achse in 0,1 °
static volatile int16_t s_pitchTenths = 0; // Neigung Y-Achse in 0,1 °
static bool s_htsOk = false;
static bool s_imuOk = false;
static bool s_ledOn = false;

// Master liest 7 Bytes: int16 LE Temperatur * 10 + 1 Byte LED-Zustand
// + int16 LE Roll * 10 + int16 LE Pitch * 10
static void onRequestHandler()
{
    uint16_t raw = (uint16_t)s_tempTenths;
    Wire.write((uint8_t)(raw & 0xFF));
    Wire.write((uint8_t)(raw >> 8));
    Wire.write((uint8_t)(s_ledOn ? 1 : 0));
    uint16_t roll = (uint16_t)s_rollTenths;
    Wire.write((uint8_t)(roll & 0xFF));
    Wire.write((uint8_t)(roll >> 8));
    uint16_t pitch = (uint16_t)s_pitchTenths;
    Wire.write((uint8_t)(pitch & 0xFF));
    Wire.write((uint8_t)(pitch >> 8));
}

// Master schreibt Kommando-Byte: 0x01 = LED (LED_BUILTIN) umschalten
#define CMD_TOGGLE_LED 0x01
static void onReceiveHandler(int numBytes)
{
    (void)numBytes;
    while (Wire.available()) {
        uint8_t cmd = Wire.read();
        if (cmd == CMD_TOGGLE_LED) {
            s_ledOn = !s_ledOn;
            digitalWrite(LED_BUILTIN, s_ledOn ? HIGH : LOW);
            Serial.print("I2C cmd 0x01: LED -> ");
            Serial.println(s_ledOn ? "AN" : "AUS");
        }
    }
}

void setup()
{
    Serial.begin(115200);
    delay(300);
    Serial.println("\n=== Nano 33 BLE Sense: I2C-Slave (Temp + LED + Lage) ===");

    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);

    s_htsOk = HTS.begin();
    Serial.println(s_htsOk ? "HTS221 OK (Wire1, interner Sensor-Bus)"
                           : "HTS221 nicht gefunden — Temperatur bleibt 0");

    s_imuOk = IMU.begin();
    Serial.println(s_imuOk ? "LSM9DS1 OK (Wire1, interner Sensor-Bus)"
                           : "LSM9DS1 nicht gefunden — Neigung bleibt 0");

    Wire.begin(I2C_SLAVE_ADDR); // Slave-Modus auf A4/A5
    Wire.onRequest(onRequestHandler);
    Wire.onReceive(onReceiveHandler);
    Serial.println("I2C-Slave gestartet @ 0x08 (A4=SDA, A5=SCL)");
}

void loop()
{
    static uint32_t lastImu = 0;
    static uint32_t lastTemp = 0;
    uint32_t now = millis();

    // IMU mit ~20 Hz abfragen, damit Bewegungen fluessig uebertragen werden
    if (s_imuOk && now - lastImu >= 50) {
        lastImu = now;
        float ax, ay, az;
        if (IMU.accelerationAvailable()) {
            IMU.readAcceleration(ax, ay, az); // in g
            // Neigungswinkel der X-Achse: + = +X-Seite zeigt nach unten
            float rollDeg = atan2f(-ax, az) * 180.0f / (float)M_PI;
            s_rollTenths = (int16_t)lroundf(rollDeg * 10.0f);
            // Neigungswinkel der Y-Achse: + = +Y-Seite zeigt nach unten
            float pitchDeg = atan2f(-ay, az) * 180.0f / (float)M_PI;
            s_pitchTenths = (int16_t)lroundf(pitchDeg * 10.0f);
        }
    }

    if (s_htsOk && now - lastTemp >= 500) {
        lastTemp = now;
        float t = HTS.readTemperature(); // °C
        s_tempTenths = (int16_t)lroundf(t * 10.0f);
        Serial.print("Temperatur: ");
        Serial.print(t, 1);
        Serial.print(" C (raw ");
        Serial.print(s_tempTenths);
        Serial.print("), Neigung X: ");
        Serial.print(s_rollTenths / 10.0f, 1);
        Serial.print(" ° (raw ");
        Serial.print(s_rollTenths);
        Serial.print("), Neigung Y: ");
        Serial.print(s_pitchTenths / 10.0f, 1);
        Serial.print(" ° (raw ");
        Serial.print(s_pitchTenths);
        Serial.println(")");
    }
    delay(5);
}
