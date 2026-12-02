#include "commands.h"

#include <Arduino.h>

#include "actuators.h"
#include "espnow_hub.h"
#include "garden_proto.h"
#include "net.h"
#include "state.h"

namespace {

CmdResult ok() {
    return {true, false, nullptr};
}

CmdResult fail(const char* error) {
    return {false, false, error};
}

CmdResult pump_command(const gm::Command& cmd, CmdSource src) {
    const uint32_t now = millis();
    if (!cmd.on) {
        pump.request_off();
        set_pump(false);
        return ok();
    }
    // Automatic = Node A's own offline fallback or the RuleChain ("auto":true); both get the
    // interlock's minimum interval, people (dashboard, web page, IR) do not.
    const bool automatic = src == CmdSource::AUTO || cmd.automatic;
    const gl::PumpDeny deny = pump.request_on(now, static_cast<uint16_t>(cmd.value), automatic,
                                              g.a.tank_pct, nodeb_age_ms(now));
    g.a.last_deny = gl::deny_name(deny);
    if (deny != gl::PumpDeny::NONE) {
        char event[96];
        snprintf(event, sizeof event, "{\"type\":\"interlock\",\"reason\":\"%s\"}", g.a.last_deny);
        net_publish("garden/node-a/event", event);
        return fail(g.a.last_deny);
    }
    set_pump(true);
    return ok();
}

}  // namespace

CmdResult handle_command(const gm::Command& cmd, CmdSource src) {
    switch (cmd.method) {
        case gm::Method::SET_PUMP:
            return pump_command(cmd, src);
        case gm::Method::SET_FAN:
            set_fan(static_cast<uint8_t>(cmd.value));
            return ok();
        case gm::Method::SET_GROW_LIGHT:
            set_grow_light(cmd.on, cmd.color);
            return ok();
        case gm::Method::SET_MODE:
            g.a.mode_auto = cmd.mode_auto;
            return ok();
        case gm::Method::SET_SHADE:
        case gm::Method::BUZZ: {
            const gp::Op op = cmd.method == gm::Method::SET_SHADE ? gp::Op::SET_SHADE : gp::Op::BUZZ;
            if (!hub_send_command(cmd.id, static_cast<uint8_t>(op), static_cast<int16_t>(cmd.value))) {
                return fail("node_b_unreachable");
            }
            return {false, true, nullptr};
        }
        case gm::Method::GET_STATE:
            return ok();
    }
    return fail("bad_method");
}
