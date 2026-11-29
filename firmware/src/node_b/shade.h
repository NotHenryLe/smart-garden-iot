#pragma once

#include <stdint.h>

void shade_begin();
// Moves the MG90 shade servo; false (and no move) outside 0-180 degrees.
bool shade_set(int16_t deg);
uint8_t shade_angle();
