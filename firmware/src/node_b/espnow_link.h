// ESP-NOW link from Node B to Node A (T06): pairing on the router's channel,
// telemetry and motion frames, command execution with acknowledgements.
#pragma once

#include <stdint.h>

#include "garden_proto.h"

void link_begin();
void link_poll(uint32_t now_ms);
bool link_up();
uint8_t link_channel();
void link_send_telemetry(const gp::TelemetryPayload& p);
void link_send_motion(const gp::TelemetryPayload& p);
// The handler executes a command and returns a gp::AckResult code.
void set_command_handler(uint8_t (*fn)(const gp::CommandPayload&));
