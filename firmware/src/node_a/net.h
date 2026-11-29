#pragma once

#include <stdint.h>

void net_begin();
void net_poll(uint32_t now_ms);
bool net_publish(const char* topic, const char* payload, bool retained = false);
bool net_online();               // MQTT session to the gateway is up
uint32_t net_offline_ms(uint32_t now_ms);  // how long MQTT has been down (0 when online)
uint64_t epoch_ms();             // 0 until NTP has set the clock
int local_hour();                // -1 until NTP has set the clock
