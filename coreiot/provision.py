"""Creates the smart-garden objects on CoreIOT or a local ThingsBoard through its REST API:
device profiles, the gateway device and the two node devices, default attributes.
Idempotent: re-running updates what exists.

Credentials come from the environment or coreiot/.env (never committed):
    TB_URL=https://app.coreiot.io   TB_USER=you@example.com   TB_PASSWORD=...

    python coreiot/provision.py --env-prefix COREIOT     # writes tokens into gateway/.env
    python coreiot/provision.py --env-prefix LOCAL
"""

from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path
from collections.abc import Callable
from typing import Any

import httpx

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))

import profiles  # noqa: E402

RULE_CHAIN_FILE = Path(__file__).resolve().parent / "rule_chains" / "garden_automation.json"
DASHBOARD_FILE = Path(__file__).resolve().parent / "dashboards" / "smart_garden.json"

GATEWAY = ("SG-Gateway", "garden-gateway", True)
NODE_A = ("SG-NodeA-Controller", "garden-controller", False)
NODE_B = ("SG-NodeB-Tank", "garden-tank", False)

NODE_A_SHARED_DEFAULTS = {
    "soil_dry": 35,
    "fan_on_c": 33.0,
    "fan_full_c": 35.0,
    "light_low": 30,
    "light_from_h": 6,
    "light_to_h": 18,
    "tank_block": 10,
    "pump_max_s": 30,
    "auto_min_interval_s": 300,
}
GATEWAY_SHARED_DEFAULTS = {"report_interval_s": 10}
INACTIVITY_TIMEOUT_MS = 120000


def load_env(dotenv: Path) -> dict[str, str]:
    """Settings from coreiot/.env, overridden by environment variables (standard .env precedence)."""
    from dotenv import dotenv_values

    env = {k: v for k, v in dotenv_values(dotenv).items() if v} if dotenv.exists() else {}
    env.update({k: v for k, v in os.environ.items() if v})
    return env


def login(
    url: str,
    user: str,
    password: str,
    code_prompt: Callable[[str], str] | None = None,
    transport: httpx.BaseTransport | None = None,
) -> httpx.Client:
    """Logs in; accounts with two-factor auth (CoreIOT) need code_prompt to read the one-time code."""
    client = httpx.Client(base_url=url.rstrip("/"), timeout=30, transport=transport)
    r = client.post("/api/auth/login", json={"username": user, "password": password})
    r.raise_for_status()
    body = r.json()
    token = body["token"]
    if body.get("scope") == "PRE_VERIFICATION_TOKEN":
        token = _two_factor(client, token, code_prompt)
    client.headers["X-Authorization"] = f"Bearer {token}"
    return client


def _two_factor(client: httpx.Client, pre_token: str, code_prompt: Callable[[str], str] | None) -> str:
    """Completes ThingsBoard two-factor login: the code goes to the user, who types it."""
    if code_prompt is None:
        raise RuntimeError("this account uses two-factor authentication: run provision.py in a terminal "
                           "so it can ask for the one-time code")
    auth = {"X-Authorization": f"Bearer {pre_token}"}
    r = client.get("/api/auth/2fa/providers", headers=auth)
    r.raise_for_status()
    providers = [p if isinstance(p, dict) else {"type": p} for p in r.json()]
    provider = next((p for p in providers if p.get("default")), providers[0])
    kind = provider["type"]
    if kind in ("EMAIL", "SMS"):
        client.post("/api/auth/2fa/verification/send", params={"providerType": kind}, headers=auth).raise_for_status()
    where = f" sent to {provider['contact']}" if provider.get("contact") else ""
    code = code_prompt(f"Two-factor code ({kind}{where}): ").strip()
    r = client.post("/api/auth/2fa/verification/check", params={"providerType": kind, "verificationCode": code},
                    headers=auth)
    if r.status_code >= 400:
        message = r.json().get("message", r.text) if r.headers.get("content-type", "").startswith("application/json") else r.text
        raise RuntimeError(f"two-factor check failed: {message}")
    return r.json()["token"]


def _find_profile(tb: httpx.Client, name: str) -> dict[str, Any] | None:
    r = tb.get("/api/deviceProfiles", params={"pageSize": 100, "page": 0, "textSearch": name})
    r.raise_for_status()
    return next((p for p in r.json()["data"] if p["name"] == name), None)


def ensure_device_profile(tb: httpx.Client, name: str, profile_data: dict[str, Any] | None = None) -> str:
    """Creates the profile if missing; when profile_data is given, replaces its alarm rules."""
    profile = _find_profile(tb, name)
    if profile is None:
        profile = {
            "name": name,
            "type": "DEFAULT",
            "transportType": "DEFAULT",
            "provisionType": "DISABLED",
            "profileData": {
                "configuration": {"type": "DEFAULT"},
                "transportConfiguration": {"type": "DEFAULT"},
                "provisionConfiguration": {"type": "DISABLED", "provisionDeviceSecret": None},
                "alarms": [],
            },
        }
    elif profile_data is None:
        return profile["id"]["id"]
    if profile_data is not None:
        profile["profileData"]["alarms"] = profile_data.get("alarms", [])
    r = tb.post("/api/deviceProfile", json=profile)
    r.raise_for_status()
    return r.json()["id"]["id"]


def ensure_device(tb: httpx.Client, name: str, profile: str, is_gateway: bool = False) -> tuple[str, str]:
    """Returns (device id, access token); creates or re-profiles the device as needed."""
    profile_id = ensure_device_profile(tb, profile)
    r = tb.get("/api/tenant/devices", params={"deviceName": name})
    if r.status_code == 404:
        device: dict[str, Any] = {"name": name}
    else:
        r.raise_for_status()
        device = r.json()
    info = device.get("additionalInfo") or {}
    if device.get("deviceProfileId", {}).get("id") != profile_id or bool(info.get("gateway")) != is_gateway:
        device["deviceProfileId"] = {"id": profile_id, "entityType": "DEVICE_PROFILE"}
        device["type"] = profile
        device["additionalInfo"] = {**info, "gateway": is_gateway, "overwriteActivityTime": False}
        r = tb.post("/api/device", json=device)
        r.raise_for_status()
        device = r.json()
    device_id = device["id"]["id"]
    r = tb.get(f"/api/device/{device_id}/credentials")
    r.raise_for_status()
    return device_id, r.json()["credentialsId"]


def import_rule_chain(tb: httpx.Client, chain: dict[str, Any]) -> str:
    """Creates or replaces the rule chain with the same name; returns its id."""
    name = chain["ruleChain"]["name"]
    r = tb.get("/api/ruleChains", params={"pageSize": 100, "page": 0, "textSearch": name})
    r.raise_for_status()
    existing = next((c for c in r.json()["data"] if c["name"] == name), None)
    if existing is None:
        r = tb.post("/api/ruleChain", json=chain["ruleChain"])
        r.raise_for_status()
        existing = r.json()
    chain_id = existing["id"]["id"]
    metadata = {**chain["metadata"], "ruleChainId": {"entityType": "RULE_CHAIN", "id": chain_id}}
    r = tb.get(f"/api/ruleChain/{chain_id}/metadata")
    if r.status_code == 200 and "version" in r.json():
        metadata["version"] = r.json()["version"]  # optimistic locking on newer ThingsBoard
    r = tb.post("/api/ruleChain/metadata", json=metadata)
    if r.status_code >= 400:
        raise RuntimeError(f"rule chain import failed: {r.status_code} {r.text[:500]}")
    return chain_id


def import_dashboard(tb: httpx.Client, dashboard: dict[str, Any]) -> str:
    """Creates the dashboard, or replaces the one with the same title (keeping its id); returns the id."""
    title = dashboard["title"]
    r = tb.get("/api/tenant/dashboards", params={"pageSize": 100, "page": 0, "textSearch": title})
    r.raise_for_status()
    existing = next((d for d in r.json()["data"] if d["title"] == title), None)
    body = dict(dashboard)
    if existing is not None:
        current = tb.get(f"/api/dashboard/{existing['id']['id']}").json()
        body["id"] = current["id"]
        if "version" in current:
            body["version"] = current["version"]  # optimistic locking on newer ThingsBoard
    r = tb.post("/api/dashboard", json=body)
    if r.status_code >= 400:
        raise RuntimeError(f"dashboard import failed: {r.status_code} {r.text[:500]}")
    return r.json()["id"]["id"]


def set_default_rule_chain(tb: httpx.Client, profile_name: str, chain_id: str) -> None:
    profile = _find_profile(tb, profile_name)
    profile["defaultRuleChainId"] = {"entityType": "RULE_CHAIN", "id": chain_id}
    r = tb.post("/api/deviceProfile", json=profile)
    r.raise_for_status()


def set_attributes(tb: httpx.Client, device_id: str, scope: str, values: dict[str, Any]) -> None:
    r = tb.post(f"/api/plugins/telemetry/DEVICE/{device_id}/attributes/{scope}", json=values)
    r.raise_for_status()


def provision(tb: httpx.Client) -> dict[str, dict[str, str]]:
    """Creates/updates everything; returns {device name: {"id", "token"}}."""
    ensure_device_profile(tb, GATEWAY[1])
    ensure_device_profile(tb, NODE_A[1], profiles.controller_profile_data())
    ensure_device_profile(tb, NODE_B[1], profiles.tank_profile_data())
    chain_id = import_rule_chain(tb, json.loads(RULE_CHAIN_FILE.read_text(encoding="utf-8")))
    for profile in (NODE_A[1], NODE_B[1]):
        set_default_rule_chain(tb, profile, chain_id)
    import_dashboard(tb, json.loads(DASHBOARD_FILE.read_text(encoding="utf-8")))
    result: dict[str, dict[str, str]] = {}
    for name, profile, is_gateway in (GATEWAY, NODE_A, NODE_B):
        device_id, token = ensure_device(tb, name, profile, is_gateway)
        result[name] = {"id": device_id, "token": token}
    set_attributes(tb, result[NODE_A[0]]["id"], "SHARED_SCOPE", NODE_A_SHARED_DEFAULTS)
    set_attributes(tb, result[GATEWAY[0]]["id"], "SHARED_SCOPE", GATEWAY_SHARED_DEFAULTS)
    for name in (NODE_A[0], NODE_B[0]):
        set_attributes(tb, result[name]["id"], "SERVER_SCOPE", {"inactivityTimeout": INACTIVITY_TIMEOUT_MS})
    return result


def write_env(path: Path, values: dict[str, str]) -> None:
    """Sets KEY=value lines in a .env file, keeping the other lines."""
    lines = path.read_text(encoding="utf-8").splitlines() if path.exists() else []
    remaining = dict(values)
    out = []
    for line in lines:
        key = line.split("=", 1)[0].strip()
        if key in remaining:
            out.append(f"{key}={remaining.pop(key)}")
        else:
            out.append(line)
    out += [f"{k}={v}" for k, v in remaining.items()]
    path.write_text("\n".join(out) + "\n", encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description="Provision the smart-garden devices on CoreIOT/ThingsBoard")
    parser.add_argument("--env-prefix", choices=["COREIOT", "LOCAL"], required=True)
    parser.add_argument("--write-env", type=Path, default=ROOT / "gateway" / ".env")
    args = parser.parse_args()

    env = load_env(Path(__file__).resolve().parent / ".env")
    missing = [k for k in ("TB_URL", "TB_USER", "TB_PASSWORD") if not env.get(k)]
    if missing:
        sys.exit(f"missing {', '.join(missing)} (set them in coreiot/.env)")

    tb = login(env["TB_URL"], env["TB_USER"], env["TB_PASSWORD"], code_prompt=input)
    result = provision(tb)
    write_env(
        args.write_env,
        {
            f"{args.env_prefix}_GATEWAY_TOKEN": result[GATEWAY[0]]["token"],
            f"{args.env_prefix}_NODE_A_TOKEN": result[NODE_A[0]]["token"],
        },
    )
    for name, info in result.items():
        print(f"{name}: id {info['id']}")
    print(f"tokens written to {args.write_env}")


if __name__ == "__main__":
    main()
