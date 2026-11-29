#pragma once

#include <stdint.h>

void tank_begin();
// Distance to the water surface in mm: median of 5 pings, 0 when there is no echo.
uint16_t tank_read_mm();
