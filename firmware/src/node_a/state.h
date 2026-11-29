// Shared runtime state of Node A (garden controller).
#pragma once

#include <Arduino.h>

#include "fw_config.h"
#include "garden_logic.h"
#include "garden_msgs.h"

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
};

extern NodeA g;
extern gl::PumpInterlock pump;

// Milliseconds since Node B was last heard (UINT32_MAX if never).
uint32_t nodeb_age_ms(uint32_t now_ms);

// Tank level the interlock may trust: -1 when Node B is silent or its sensor failed.
int16_t trusted_tank_pct(uint32_t now_ms);
