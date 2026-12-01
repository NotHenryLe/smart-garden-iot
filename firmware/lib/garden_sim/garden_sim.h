// Sensor simulation for the bench and the demo, used where a real sensor has no
// suitable environment (no soil for the soil probe, no MQ-135 wired, ...).
// Each sensor is either read for real or replaced by a simulated value; the
// simulated garden reacts to the pump (soil gets wetter, the tank drains) and the
// soil dries slowly, so the automation can be shown end to end.
// Simulated sensors are always named in the telemetry key "sim" (garden_msgs).
// Pure C++ (no Arduino), unit-tested in the native environment.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace gs {

enum Sensor : uint8_t {
    SOIL = 1 << 0,   // Node A soil moisture (%)
    LIGHT = 1 << 1,  // Node A light level (%)
    TANK = 1 << 2,   // Node B tank level (%)
    FLAME = 1 << 3,  // Node B flame detected
    AIR = 1 << 4,    // Node B MQ-135 air ratio
};
constexpr uint8_t ALL = SOIL | LIGHT | TANK | FLAME | AIR;

struct SimParams {
    float soil_dry_pct_per_min = 1.0f;  // evaporation
    float soil_pct_per_pump_s = 1.5f;   // a 15 s run adds ~22 %
    float tank_pct_per_pump_s = 1.0f;   // a 15 s run uses 15 % of the tank
    float soil_start = 45.0f;
    float tank_start = 80.0f;
    uint8_t light_start = 60;
    float air_start = 1.0f;
};

class SimGarden {
public:
    explicit SimGarden(const SimParams& p);

    void set_mask(uint8_t mask) { mask_ = mask & ALL; }
    uint8_t mask() const { return mask_; }
    void enable(Sensor s, bool on) { mask_ = on ? (mask_ | s) : (mask_ & ~s); }
    bool active(Sensor s) const { return (mask_ & s) != 0; }

    // Advances the model to now_ms; pump_on is the pump state since the last call.
    void step(uint32_t now_ms, bool pump_on);

    void set_soil(float pct);
    void set_light(int pct);
    void set_tank(float pct);
    void set_flame(bool on) { flame_ = on; }
    void set_air_ratio(float r);

    uint8_t soil_pct() const;
    uint8_t light_pct() const { return light_; }
    int16_t tank_pct() const;
    bool flame() const { return flame_; }
    float air_ratio() const { return air_; }

private:
    SimParams p_;
    uint8_t mask_ = 0;
    bool has_time_ = false;
    uint32_t last_ms_ = 0;
    float soil_;
    float tank_;
    uint8_t light_;
    bool flame_ = false;
    float air_;
};

// "soil,tank,air" for a mask (empty string for 0). Returns out.
const char* mask_names(uint8_t mask, char* out, size_t cap);

// Applies one text command and writes a one-line answer to `reply`:
//   sim                      -> status
//   sim off | sim all on     -> every sensor real / simulated
//   sim <sensor> on|off|real -> simulate (keeping the current value) / read for real
//   sim <sensor> <value>     -> simulate with this value (soil/light/tank 0-100,
//                               flame 0|1, air 0-10)
//   sim tank refill          -> simulated tank back to 100 %
// Sensors: soil, light, tank, flame, air. Returns false (state unchanged) on bad input.
bool apply_text(SimGarden& s, const char* line, char* reply, size_t cap);

}  // namespace gs
