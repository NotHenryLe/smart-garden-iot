"""Read-only check of what provision.py created on CoreIOT/ThingsBoard.

    python coreiot/diagnose.py [--out docs/evidence/coreiot_diagnose.json]

Logs in like provision.py (asks for the two-factor code in the terminal), changes
nothing, and writes a JSON report without tokens: device profiles and their default
rule chain, the Garden automation chain (nodes as stored by the server), the devices
with their latest telemetry keys, active alarms and recent rule-node error events.
"""

from __future__ import annotations

import argparse
import json
import sys
import time
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))

import provision  # noqa: E402


def _page(tb, path: str, **params) -> list[dict]:
    r = tb.get(path, params={"pageSize": 100, "page": 0, **params})
    r.raise_for_status()
    body = r.json()
    return body["data"] if isinstance(body, dict) and "data" in body else body


def report(tb) -> dict[str, Any]:
    out: dict[str, Any] = {"generated_ms": int(time.time() * 1000)}
    chains = {c["id"]["id"]: c["name"] for c in _page(tb, "/api/ruleChains")}
    out["rule_chains"] = sorted(chains.values())
    profiles = {}
    for name in (provision.GATEWAY[1], provision.NODE_A[1], provision.NODE_B[1]):
        p = provision._find_profile(tb, name)
        if p is None:
            profiles[name] = None
            continue
        default = (p.get("defaultRuleChainId") or {}).get("id")
        profiles[name] = {"default_rule_chain": chains.get(default, default),
                          "alarms": [a["alarmType"] for a in p["profileData"].get("alarms") or []]}
    out["profiles"] = profiles

    chain_id = next((cid for cid, n in chains.items() if n == "Garden automation"), None)
    if chain_id:
        md = tb.get(f"/api/ruleChain/{chain_id}/metadata").json()
        nodes = md["nodes"]
        out["chain_nodes"] = [{"name": n["name"], "type": n["type"].rsplit(".", 1)[-1],
                               "configurationVersion": n.get("configurationVersion")} for n in nodes]
        out["chain_connections"] = len(md["connections"])
        errors = []
        tenant = tb.get("/api/auth/user").json()["tenantId"]["id"]
        for n in nodes:
            r = tb.get(f"/api/events/RULE_NODE/{n['id']['id']}/ERROR",
                       params={"tenantId": tenant, "pageSize": 3, "page": 0, "sortProperty": "createdTime",
                               "sortOrder": "DESC"})
            if r.status_code == 200:
                for e in r.json().get("data", []):
                    errors.append({"node": n["name"], "time": e.get("createdTime"),
                                   "error": (e.get("body") or {}).get("error")})
        out["rule_node_errors"] = errors

    devices = {}
    for name in (provision.GATEWAY[0], provision.NODE_A[0], provision.NODE_B[0]):
        r = tb.get("/api/tenant/devices", params={"deviceName": name})
        if r.status_code != 200:
            devices[name] = None
            continue
        d = r.json()
        did = d["id"]["id"]
        keys = tb.get(f"/api/plugins/telemetry/DEVICE/{did}/keys/timeseries").json()
        latest = tb.get(f"/api/plugins/telemetry/DEVICE/{did}/values/timeseries",
                        params={"keys": "mode,soil,pump,pump_ready,fan,tank_pct,nodes_online"}).json()
        alarms = tb.get(f"/api/alarm/DEVICE/{did}", params={"pageSize": 20, "page": 0, "searchStatus": "ACTIVE"})
        devices[name] = {
            "profile": d.get("type"),
            "gateway": bool((d.get("additionalInfo") or {}).get("gateway")),
            "timeseries_keys": sorted(keys),
            "latest": {k: v[0] for k, v in latest.items()} if isinstance(latest, dict) else latest,
            "active_alarms": [a["type"] for a in alarms.json().get("data", [])] if alarms.status_code == 200 else alarms.status_code,
        }
    out["devices"] = devices
    out["dashboards"] = [d["title"] for d in _page(tb, "/api/tenant/dashboards", textSearch="Smart Garden")]
    return out


def main() -> None:
    parser = argparse.ArgumentParser(description="Read-only report of the smart-garden objects on CoreIOT")
    parser.add_argument("--out", type=Path, default=Path("docs/evidence/coreiot_diagnose.json"))
    args = parser.parse_args()
    env = provision.load_env(Path(__file__).resolve().parent / ".env")
    tb = provision.login(env["TB_URL"], env["TB_USER"], env["TB_PASSWORD"], code_prompt=input)
    data = report(tb)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(data, indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"report written to {args.out}")


if __name__ == "__main__":
    main()
