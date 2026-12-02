"""Rule chain automation on the local ThingsBoard (Task 17, T12).

Run with:  RUN_INTEGRATION=1 pytest gateway/tests/integration/test_rule_chain.py -q
"""

from __future__ import annotations

import time

import pytest

from smart_gateway.app import GatewayApp

from .stack import provision_local, tb_client, wait_for
from .test_alarms import active_alarms

pytestmark = pytest.mark.integration


def offset_to_local_hour(hour: int) -> float:
    """Seconds to add to 'now' so the timestamp falls in `hour` (Asia/Ho_Chi_Minh, UTC+7)."""
    current = (int(time.time() // 3600) + 7) % 24
    return ((hour - current) % 24) * 3600.0


def sent(sim, node: str, method: str) -> list:
    with sim.lock:
        return [params for n, m, params in sim.commands if n == node and m == method]


@pytest.fixture
def stack(sim_nodes_factory):
    tb = tb_client()
    tokens, ids = provision_local(tb)
    app = GatewayApp.from_files(target="local", env=tokens)
    app.start()
    try:
        yield tb, ids, sim_nodes_factory
    finally:
        app.stop()


def test_auto_watering_when_soil_dry(stack):
    _, _, make_sim = stack
    sim = make_sim()
    sim.force_a["soil"] = 20
    assert wait_for(lambda: sent(sim, "node-a", "setPump"), 20), "no setPump from the rule chain"
    assert sent(sim, "node-a", "setPump")[0] == {"on": True, "duration": 15, "auto": True}


def test_manual_mode_never_waters(stack):
    _, _, make_sim = stack
    sim = make_sim()
    sim.force_a.update(mode="manual", soil=20)
    time.sleep(15)
    assert sent(sim, "node-a", "setPump") == []


def test_fan_half_speed_when_warm(stack):
    _, _, make_sim = stack
    sim = make_sim()
    sim.force_a["temperature"] = 34.0
    assert wait_for(lambda: {"level": 50} in sent(sim, "node-a", "setFan"), 20), "no setFan 50 at 34 C"
    assert {"level": 100} not in sent(sim, "node-a", "setFan")


def test_fan_full_speed_when_hot(stack):
    _, _, make_sim = stack
    sim = make_sim()
    sim.force_a["temperature"] = 36.0
    assert wait_for(lambda: {"level": 100} in sent(sim, "node-a", "setFan"), 20), "no setFan 100 at 36 C"


def test_grow_light_in_daytime_only(stack):
    _, _, make_sim = stack
    sim = make_sim(ts_offset_s=offset_to_local_hour(10))
    sim.force_a["light"] = 10
    assert wait_for(lambda: {"on": True} in sent(sim, "node-a", "setGrowLight"), 20), "no grow light at 10:00"


def test_grow_light_hours_from_dashboard(stack):
    tb, ids, make_sim = stack
    r = tb.post(f"/api/plugins/telemetry/DEVICE/{ids['SG-NodeA-Controller']}/SHARED_SCOPE",
                json={"light_from_h": 0, "light_to_h": 24})
    r.raise_for_status()
    sim = make_sim(ts_offset_s=offset_to_local_hour(22))
    sim.force_a["light"] = 10
    assert wait_for(lambda: {"on": True} in sent(sim, "node-a", "setGrowLight"), 20), "no grow light at 22:00 (0-24 h)"


def test_night_motion_alarm_and_buzz(stack):
    tb, ids, make_sim = stack
    sim = make_sim(ts_offset_s=offset_to_local_hour(23))
    sim.force_b["motion"] = True
    assert wait_for(lambda: sent(sim, "node-b", "buzz"), 20), "no buzz at 23:00"
    assert sent(sim, "node-b", "buzz")[0] == {"ms": 2000}
    assert wait_for(lambda: "Night motion" in active_alarms(tb, ids["SG-NodeB-Tank"]), 10)


def test_daytime_motion_is_ignored(stack):
    _, _, make_sim = stack
    sim = make_sim(ts_offset_s=offset_to_local_hour(14))
    sim.force_b["motion"] = True
    time.sleep(12)
    assert sent(sim, "node-b", "buzz") == []


def test_node_offline_alarm(stack):
    tb, ids, make_sim = stack
    node_b = ids["SG-NodeB-Tank"]
    r = tb.post(f"/api/plugins/telemetry/DEVICE/{node_b}/attributes/SERVER_SCOPE", json={"inactivityTimeout": 10000})
    r.raise_for_status()
    sim = make_sim()
    assert wait_for(lambda: sim.b["espnow_rx"] > 2, 15)
    sim.node_b_enabled = False
    assert wait_for(lambda: "Node offline" in active_alarms(tb, node_b), 150, period_s=5), "no Node offline alarm"
    sim.node_b_enabled = True
    assert wait_for(lambda: "Node offline" not in active_alarms(tb, node_b), 30), "alarm not cleared on activity"
