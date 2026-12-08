#pragma once

#include <stdint.h>

enum class IrKey { NONE, K0, K1, K2, K3, OK };

void local_ui_begin();
// Updates the LCD and reads the IR receiver; returns the key pressed, if any.
IrKey local_ui_poll(uint32_t now_ms);
void local_ui_next_page();
// Shows two lines right away (OTA progress); the pages resume on the next page turn.
void local_ui_show(const char* line0, const char* line1);
