"""Device-profile alarm rules on the local ThingsBoard (Task 16).

Run with:  RUN_INTEGRATION=1 pytest gateway/tests/integration -q
"""

from __future__ import annotations

import httpx
import pytest

from smart_gateway.app import GatewayApp

from .stack import provision_local, tb_client, wait_for

pytestmark = pytest.mark.integration


def active_alarms(tb: httpx.Client, device_id: str) -> list[str]:
    r = tb.get(
        f"/api/alarm/DEVICE/{device_id}",
        params={"pageSize": 20, "page": 0, "searchStatus": "ACTIVE", "fetchOriginator": "false"},
    )
    r.raise_for_status()
    return [a["type"] for a in r.json()["data"]]


def test_high_temperature_alarm_raised_and_cleared(sim_nodes_factory):
    tb = tb_client()
    tokens, ids = provision_local(tb)
    app = GatewayApp.from_files(target="local", env=tokens)
    app.start()
    try:
        sim = sim_nodes_factory()
        node_a = ids["SG-NodeA-Controller"]
        sim.force_a["temperature"] = 36.0
        assert wait_for(lambda: "High temperature" in active_alarms(tb, node_a), 20), "alarm not raised"
        sim.force_a["temperature"] = 32.0
        assert wait_for(lambda: "High temperature" not in active_alarms(tb, node_a), 20), "alarm not cleared"
    finally:
        app.stop()


def test_tank_low_alarm(sim_nodes_factory):
    tb = tb_client()
    tokens, ids = provision_local(tb)
    app = GatewayApp.from_files(target="local", env=tokens)
    app.start()
    try:
        sim = sim_nodes_factory()
        node_b = ids["SG-NodeB-Tank"]
        sim.force_b["tank_pct"] = 12
        assert wait_for(lambda: "Tank low" in active_alarms(tb, node_b), 20), "alarm not raised"
        sim.force_b["tank_pct"] = 25
        assert wait_for(lambda: "Tank low" not in active_alarms(tb, node_b), 20), "alarm not cleared"
    finally:
        app.stop()


def test_fire_and_poor_air_alarms(sim_nodes_factory):
    tb = tb_client()
    tokens, ids = provision_local(tb)
    app = GatewayApp.from_files(target="local", env=tokens)
    app.start()
    try:
        sim = sim_nodes_factory()
        node_b = ids["SG-NodeB-Tank"]
        sim.force_b.update({"flame": True, "flame_raw": 900, "air_ratio": 2.2})
        assert wait_for(lambda: "Fire detected" in active_alarms(tb, node_b), 20), "fire alarm not raised"
        assert wait_for(lambda: "Poor air" in active_alarms(tb, node_b), 20), "air alarm not raised"
        sim.force_b.update({"flame": False, "flame_raw": 4095, "air_ratio": 1.0})
        assert wait_for(lambda: "Fire detected" not in active_alarms(tb, node_b), 20), "fire alarm not cleared"
        assert wait_for(lambda: "Poor air" not in active_alarms(tb, node_b), 20), "air alarm not cleared"
    finally:
        app.stop()
