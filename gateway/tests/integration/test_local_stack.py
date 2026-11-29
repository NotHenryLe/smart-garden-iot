"""End-to-end test on the local Docker stack (Mosquitto :1885 + ThingsBoard CE :9090).

Run with:  RUN_INTEGRATION=1 pytest gateway/tests/integration -q
Uses the default local test tenant (tenant@thingsboard.org / tenant).
"""

from __future__ import annotations

import time

import httpx
import pytest

from smart_gateway.app import GatewayApp

from .stack import provision_local, tb_client, wait_for

pytestmark = pytest.mark.integration


def latest(tb: httpx.Client, device_id: str, key: str):
    r = tb.get(f"/api/plugins/telemetry/DEVICE/{device_id}/values/timeseries", params={"keys": key})
    r.raise_for_status()
    values = r.json().get(key)
    return values[0]["value"] if values else None


def test_gateway_forwards_both_nodes_and_rpc(local_stack):
    tb, ids = local_stack["tb"], local_stack["ids"]

    assert wait_for(lambda: latest(tb, ids["SG-NodeA-Controller"], "temperature"), 30), "no Node A telemetry"
    assert wait_for(lambda: latest(tb, ids["SG-NodeB-Tank"], "tank_pct"), 30), "no Node B telemetry"

    t0 = time.time()
    r = tb.post(f"/api/plugins/rpc/twoway/{ids['SG-NodeA-Controller']}", json={"method": "getState", "params": {}})
    assert r.status_code == 200, r.text
    assert r.json()["ok"] is True
    assert time.time() - t0 < 5

    assert wait_for(lambda: latest(tb, ids["SG-Gateway"], "nodes_online") == "2", 30), "gateway stats missing"


@pytest.fixture
def local_stack(sim_nodes_factory):
    tb = tb_client()
    tokens, ids = provision_local(tb)
    app = GatewayApp.from_files(target="local", env=tokens)
    app.start()
    sim = sim_nodes_factory()
    try:
        yield {"tb": tb, "ids": ids, "app": app, "sim": sim}
    finally:
        sim.stop()
        app.stop()
