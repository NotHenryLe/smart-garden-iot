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

}  // namespace

void actuators_begin() {
    pinMode(pins::PUMP, OUTPUT);
    pinMode(pins::USB_CH2, OUTPUT);
    usb_switch(pins::PUMP, false);
    usb_switch(pins::USB_CH2, false);
    pinMode(pins::FAN, OUTPUT);
    analogWrite(pins::FAN, 0);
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
    analogWrite(pins::FAN, level * 255 / 100);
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
    analogWrite(pins::FAN, 255);
    delay(2000);
    analogWrite(pins::FAN, 0);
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
