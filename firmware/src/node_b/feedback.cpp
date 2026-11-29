#include "feedback.h"

#include <Adafruit_NeoPixel.h>
#include <Arduino.h>

#include "pins_node_b.h"

namespace {

constexpr uint8_t BUZZER_CH = 4;
constexpr uint32_t TONE_HZ = 2000;
constexpr uint8_t BAR_FIRST = 15;  // rows 4 and 5 of the 5x5 matrix
constexpr uint8_t BAR_LEN = 10;

Adafruit_NeoPixel matrix(pins::MATRIX_COUNT, pins::MATRIX, NEO_GRB + NEO_KHZ800);
bool buzzing = false;
uint32_t buzz_start_ms = 0;
uint32_t buzz_len_ms = 0;

}  // namespace

void feedback_begin() {
    ledcSetup(BUZZER_CH, TONE_HZ, 8);
    ledcAttachPin(pins::BUZZER, BUZZER_CH);
    ledcWrite(BUZZER_CH, 0);
    matrix.begin();
    matrix.setBrightness(20);
    matrix.clear();
    matrix.show();
}

void buzz(uint16_t ms) {
    ledcWriteTone(BUZZER_CH, TONE_HZ);
    buzzing = true;
    buzz_start_ms = millis();
    buzz_len_ms = ms;
}

void feedback_poll(uint32_t now_ms) {
    if (buzzing && now_ms - buzz_start_ms >= buzz_len_ms) {
        ledcWrite(BUZZER_CH, 0);
        buzzing = false;
    }
}

void matrix_show(bool linked, int16_t tank_pct) {
    matrix.clear();
    matrix.setPixelColor(0, linked ? matrix.Color(0, 160, 0) : matrix.Color(160, 0, 0));
    if (tank_pct >= 0) {
        const int lit = (tank_pct * BAR_LEN + 50) / 100;
        const uint32_t color = tank_pct < 15 ? matrix.Color(160, 60, 0) : matrix.Color(0, 60, 160);
        for (int i = 0; i < lit; i++) matrix.setPixelColor(BAR_FIRST + i, color);
    }
    matrix.show();
}
