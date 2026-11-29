// ESP-NOW hub on Node A (T06): receives Node B frames, relays them to MQTT,
// and forwards Node B commands with acknowledgement and retries.
#pragma once

#include <stdint.h>

void hub_begin();  // after Wi-Fi is started (net_begin)
void hub_poll(uint32_t now_ms);
// Queues a command for Node B; the MQTT reply is published when Node B acknowledges
// or after the retries run out. False when Node B is unknown or the queue is full.
bool hub_send_command(uint32_t mqtt_id, uint8_t op, int16_t arg);
