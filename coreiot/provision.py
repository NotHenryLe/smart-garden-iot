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
import os
import sys
from pathlib import Path
from typing import Any

import httpx

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))

import profiles  # noqa: E402

GATEWAY = ("SG-Gateway", "garden-gateway", True)
NODE_A = ("SG-NodeA-Controller", "garden-controller", False)
NODE_B = ("SG-NodeB-Tank", "garden-tank", False)

NODE_A_SHARED_DEFAULTS = {
    "soil_dry": 35,
    "fan_on_c": 30.0,
    "light_low": 30,
    "tank_block": 10,
    "pump_max_s": 30,
    "auto_min_interval_s": 300,
}
GATEWAY_SHARED_DEFAULTS = {"report_interval_s": 10}
INACTIVITY_TIMEOUT_MS = 120000


def login(url: str, user: str, password: str) -> httpx.Client:
    client = httpx.Client(base_url=url.rstrip("/"), timeout=30)
    r = client.post("/api/auth/login", json={"username": user, "password": password})
    r.raise_for_status()
    client.headers["X-Authorization"] = f"Bearer {r.json()['token']}"
    return client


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


def set_attributes(tb: httpx.Client, device_id: str, scope: str, values: dict[str, Any]) -> None:
    r = tb.post(f"/api/plugins/telemetry/DEVICE/{device_id}/attributes/{scope}", json=values)
    r.raise_for_status()


def provision(tb: httpx.Client) -> dict[str, dict[str, str]]:
    """Creates/updates everything; returns {device name: {"id", "token"}}."""
    ensure_device_profile(tb, GATEWAY[1])
    ensure_device_profile(tb, NODE_A[1], profiles.controller_profile_data())
    ensure_device_profile(tb, NODE_B[1], profiles.tank_profile_data())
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

    env = dict(os.environ)
    dotenv = Path(__file__).resolve().parent / ".env"
    if dotenv.exists():
        from dotenv import dotenv_values

        env.update({k: v for k, v in dotenv_values(dotenv).items() if v})
    missing = [k for k in ("TB_URL", "TB_USER", "TB_PASSWORD") if not env.get(k)]
    if missing:
        sys.exit(f"missing {', '.join(missing)} (set them in coreiot/.env)")

    tb = login(env["TB_URL"], env["TB_USER"], env["TB_PASSWORD"])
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
