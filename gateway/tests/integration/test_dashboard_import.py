"""provision.py imports the Smart Garden dashboard (Task 18) and stays idempotent.

Run with:  RUN_INTEGRATION=1 pytest gateway/tests/integration/test_dashboard_import.py -q
"""

from __future__ import annotations

import pytest

from .stack import provision_local, tb_client

pytestmark = pytest.mark.integration


def smart_garden_dashboards(tb):
    r = tb.get("/api/tenant/dashboards", params={"pageSize": 50, "page": 0, "textSearch": "Smart Garden"})
    r.raise_for_status()
    return [d for d in r.json()["data"] if d["title"] == "Smart Garden"]


def test_provision_imports_the_dashboard_once():
    tb = tb_client()
    provision_local(tb)
    provision_local(tb)  # second run updates, never duplicates
    (info,) = smart_garden_dashboards(tb)
    d = tb.get(f"/api/dashboard/{info['id']['id']}").json()
    aliases = d["configuration"]["entityAliases"].values()
    assert sorted(a["alias"] for a in aliases) == [
        "Garden nodes", "Gateway", "Node A (garden controller)", "Node B (tank & safety)"]
    assert len(d["configuration"]["widgets"]) >= 20
