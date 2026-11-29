#pragma once

#include "garden_msgs.h"

enum class CmdSource { MQTT, WEB, IR, AUTO };

struct CmdResult {
    bool ok;
    bool pending;       // forwarded to Node B; the reply comes later
    const char* error;  // set when !ok
};

// Single entry point for every command, whatever its source. Pump requests go
// through the interlock; a refusal is also published as an interlock event.
CmdResult handle_command(const gm::Command& cmd, CmdSource src);
