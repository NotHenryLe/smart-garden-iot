// Bench probe for the YoloUNO (ESP32-S3): identifies what is plugged into
// which port before the real firmware is flashed. No Wi-Fi, so the ADC2 pins
// (the I2C lines) can be read as analog too.
//
// At boot it reads the I2C lines without pull-ups (a powered I2C module has
// its own pull-ups, so SDA=1 SCL=1; an empty port floats) and scans the bus.
//   - Something answered -> "i2c mode": rescan every second.
//   - Nothing answered   -> "analog mode": I2C is released and SDA/SCL are
//     read as analog every second, so an analog module plugged into an I2C
//     port shows up as a changing sda_raw / scl_raw.
// Every line also has A0..A3 (raw 0..4095) and the levels of D3..D10.
// Order matters: switching a pin from analog back to I2C hangs the bus on
// Arduino-ESP32 2.0.17, so the probe only ever goes I2C -> analog. It also
// never scans when a line is low at boot (that hangs too).
//
// GPIO numbers from OhStem's variants/yolo_uno/pins_arduino.h (core 3.1.3).
#include <Arduino.h>
#include <Wire.h>

namespace {

constexpr uint8_t SDA_PIN = 11;  // A4 / SDA, ports I2C1..I2C4
constexpr uint8_t SCL_PIN = 12;  // A5 / SCL
constexpr uint8_t ANALOG_PINS[] = {1, 2, 3, 4};                   // A0..A3 (ADC1)
constexpr uint8_t DIGITAL_PINS[] = {6, 7, 8, 9, 10, 17, 18, 21};  // D3..D10

bool i2c_mode = false;
int boot_sda = -1;
int boot_scl = -1;

String scan(int& errors) {
    String found;
    errors = 0;
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        Wire.beginTransmission(addr);
        const uint8_t rc = Wire.endTransmission();
        if (rc == 0) {
            if (found.length()) found += ',';
            found += "0x" + String(addr, HEX);
        } else if (rc != 2) {  // 2 = address NACK, the normal "nobody here"
            errors++;
        }
    }
    return found;
}

}  // namespace

void setup() {
    Serial.begin(115200);
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);
    for (uint8_t p : DIGITAL_PINS) pinMode(p, INPUT);
    pinMode(SDA_PIN, INPUT);
    pinMode(SCL_PIN, INPUT);
    delay(1500);
    boot_sda = digitalRead(SDA_PIN);
    boot_scl = digitalRead(SCL_PIN);

    // An idle I2C bus has both lines high. If a module holds one low (an analog
    // sensor on an I2C port), scanning would wait on SCL forever: skip it.
    int errors = 0;
    String found;
    if (boot_sda == 1 && boot_scl == 1) {
        Wire.begin(SDA_PIN, SCL_PIN);
        found = scan(errors);
        i2c_mode = found.length() > 0;
        if (!i2c_mode) Wire.end();
    }
    Serial.printf("probe: boot SDA=%d SCL=%d (no pull-ups), i2c=[%s] err=%d -> %s mode\n", boot_sda, boot_scl,
                  found.c_str(), errors, i2c_mode ? "i2c" : "analog");
}

void loop() {
    if (i2c_mode) {
        int errors = 0;
        const String found = scan(errors);
        Serial.printf("P i2c=[%s] err=%d |", found.c_str(), errors);
    } else {
        Serial.printf("P sda_raw=%d scl_raw=%d |", analogRead(SDA_PIN), analogRead(SCL_PIN));
    }
    for (size_t i = 0; i < sizeof ANALOG_PINS; i++) {
        Serial.printf(" A%u=%d", static_cast<unsigned>(i), analogRead(ANALOG_PINS[i]));
    }
    Serial.print(" | D3..D10=");
    for (uint8_t p : DIGITAL_PINS) Serial.print(digitalRead(p));
    Serial.println();
    delay(1000);
}
