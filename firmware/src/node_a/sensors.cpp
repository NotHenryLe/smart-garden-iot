#include "sensors.h"

#include <DHT20.h>
#include <Wire.h>

#include "pins_node_a.h"
#include "state.h"

namespace {

constexpr uint32_t DHT_PERIOD_MS = 2000;
constexpr uint32_t ADC_PERIOD_MS = 1000;
constexpr int ADC_SAMPLES = 8;
constexpr int DHT_MAX_FAILURES = 3;

DHT20 dht(&Wire);
uint32_t last_dht_ms = 0;
uint32_t last_adc_ms = 0;
int dht_failures = DHT_MAX_FAILURES;  // invalid until the first good read

uint16_t read_avg(uint8_t pin) {
    uint32_t sum = 0;
    for (int i = 0; i < ADC_SAMPLES; i++) sum += analogRead(pin);
    return static_cast<uint16_t>(sum / ADC_SAMPLES);
}

void poll_dht() {
    // Probe first: with the DHT20 unplugged, read() polls the bus for 1 s and
    // logs an I2C error every few ms, stalling the loop (seen on the bench 01/12).
    if (dht.isConnected() && dht.read() == DHT20_OK) {
        g.a.temp_c = dht.getTemperature();
        g.a.humidity = dht.getHumidity();
        dht_failures = 0;
    } else if (dht_failures < DHT_MAX_FAILURES) {
        dht_failures++;
    }
    g.a.climate_valid = dht_failures < DHT_MAX_FAILURES;
}

void poll_adc() {
    g.light_raw = read_avg(pins::LIGHT);
    g.soil_raw = read_avg(pins::SOIL);
    uint8_t light = gl::light_percent(g.light_raw);
    g.a.light_pct = cfg::LIGHT_INVERTED ? 100 - light : light;
    g.a.soil_pct = gl::soil_percent(g.soil_raw, cfg::SOIL_RAW_DRY, cfg::SOIL_RAW_WET);
    // Raw readings stay real (and logged); only the reported percentages are replaced.
    if (g.sim.active(gs::LIGHT)) g.a.light_pct = g.sim.light_pct();
    if (g.sim.active(gs::SOIL)) g.a.soil_pct = g.sim.soil_pct();
}

}  // namespace

void i2c_scan() {
    for (uint8_t addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        if (Wire.endTransmission() == 0) Serial.printf("I2C device at 0x%02X\n", addr);
    }
}

void sensors_begin() {
    Wire.begin(pins::I2C_SDA, pins::I2C_SCL);
    i2c_scan();
    dht.begin();
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);
}

void sensors_poll(uint32_t now_ms) {
    if (now_ms - last_dht_ms >= DHT_PERIOD_MS) {
        last_dht_ms = now_ms;
        poll_dht();
    }
    if (now_ms - last_adc_ms >= ADC_PERIOD_MS) {
        last_adc_ms = now_ms;
        poll_adc();
    }
}
