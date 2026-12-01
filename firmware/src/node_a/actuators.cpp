#include "actuators.h"

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>

#include "pins_node_a.h"
#include "state.h"

namespace {

Adafruit_NeoPixel grow(pins::GROW_LED_COUNT, pins::GROW_LED, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel status(1, pins::STATUS_RGB, NEO_GRB + NEO_KHZ800);

void usb_switch(uint8_t pin, bool on) {
    digitalWrite(pin, (on == (USB_SWITCH_ACTIVE_HIGH != 0)) ? HIGH : LOW);
}

// PWM duty for a fan level, inverted for an active-low module.
void fan_write(uint8_t level) {
    const uint32_t duty = level * 255u / 100u;
    analogWrite(pins::FAN, FAN_ACTIVE_LOW ? 255 - duty : duty);
}

}  // namespace

void actuators_begin() {
    pinMode(pins::PUMP, OUTPUT);
    pinMode(pins::USB_CH2, OUTPUT);
    usb_switch(pins::PUMP, false);
    usb_switch(pins::USB_CH2, false);
    // A two-wire motor-driver fan module turns when D5 and D6 differ; a floating
    // D6 can read HIGH and run it backwards, so D6 is held LOW.
    pinMode(pins::FAN_B, OUTPUT);
    digitalWrite(pins::FAN_B, LOW);
    pinMode(pins::FAN, OUTPUT);
    fan_write(0);
    grow.begin();
    grow.clear();
    grow.show();
    status.begin();
    status.setBrightness(30);
    status_led(0x000000);
}

void set_pump(bool on) {
    usb_switch(pins::PUMP, on);
    g.a.pump = on;
}

void set_fan(uint8_t level) {
    if (level > 100) level = 100;
    fan_write(level);
    g.a.fan = level;
}

void set_grow_light(bool on, uint32_t rgb) {
    for (uint8_t i = 0; i < pins::GROW_LED_COUNT; i++) grow.setPixelColor(i, on ? rgb : 0);
    grow.show();
    g.a.grow_light = on;
    g.grow_color = rgb;
}

void status_led(uint32_t rgb) {
    status.setPixelColor(0, rgb);
    status.show();
}

void actuators_self_test() {
    Serial.println("self-test: pump");
    usb_switch(pins::PUMP, true);
    delay(2000);
    usb_switch(pins::PUMP, false);
    Serial.println("self-test: fan");
    fan_write(100);
    delay(2000);
    fan_write(g.a.fan);
    Serial.println("self-test: grow light");
    set_grow_light(true, g.grow_color);
    delay(2000);
    set_grow_light(false, g.grow_color);
    Serial.println("self-test: status LED");
    status_led(0x00FF00);
    delay(2000);
    status_led(0x000000);
    Serial.println("self-test: done");
}

void fan_port_test() {
    struct Step {
        uint8_t d5, d6;
    };
    constexpr Step STEPS[] = {{LOW, LOW}, {HIGH, LOW}, {LOW, HIGH}, {HIGH, HIGH}};
    // D5 stays on its PWM channel (0 or full duty): a plain digitalWrite would not
    // take the pin back from the LEDC peripheral.
    for (const Step& s : STEPS) {
        analogWrite(pins::FAN, s.d5 ? 255 : 0);
        digitalWrite(pins::FAN_B, s.d6);
        Serial.printf("fan test: D5=%s D6=%s -> does the fan turn? (4 s)\n", s.d5 ? "HIGH" : "LOW", s.d6 ? "HIGH" : "LOW");
        delay(4000);
    }
    digitalWrite(pins::FAN_B, LOW);
    fan_write(g.a.fan);
    Serial.println("fan test: done (report which lines the fan turned on)");
}
