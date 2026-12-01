// Shared runtime state of Node A (garden controller).
#pragma once

#include <Arduino.h>

#include "fw_config.h"
#include "garden_logic.h"
#include "garden_msgs.h"
#include "garden_sim.h"

struct NodeA {
    gm::NodeAState a{};
    gm::NodeBState b{};
    uint32_t nodeb_last_ms = 0;
    bool nodeb_seen = false;
    gl::Thresholds thr{};
    uint16_t report_interval_s = cfg::NODE_A_REPORT_MS / 1000;
    String ip;
    uint16_t soil_raw = 0;
    uint16_t light_raw = 0;
    uint32_t grow_color = 0xFF00FF;
    gs::SimGarden sim{gs::SimParams{}};
    char sim_a[24] = "";  // simulated Node A sensors, sent as "sim" in its telemetry
    char sim_b[24] = "";  // simulated Node B sensors (replaced here, on Node A)
};

extern NodeA g;
extern gl::PumpInterlock pump;

// Milliseconds since Node B was last heard (UINT32_MAX if never).
uint32_t nodeb_age_ms(uint32_t now_ms);

// Tank level the interlock may trust: -1 when Node B is silent or its sensor failed.
int16_t trusted_tank_pct(uint32_t now_ms);

// Refreshes g.sim_a / g.sim_b from the simulation mask.
void sim_update_names();
// Replaces the simulated Node B values in g.b (tank, flame, air).
void sim_apply_node_b();
// Runs one "sim ..." text command (serial monitor, web page); answer in `reply`.
bool sim_command(const char* line, char* reply, size_t cap);
