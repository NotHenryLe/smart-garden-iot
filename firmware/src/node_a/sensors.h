#pragma once

#include <stdint.h>

void sensors_begin();
void sensors_poll(uint32_t now_ms);
void i2c_scan();
