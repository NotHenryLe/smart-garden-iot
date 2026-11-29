"""Helpers for the integration tests: local ThingsBoard client, provisioning, polling."""

from __future__ import annotations

import importlib.util
import sys
import time
from collections.abc import Callable
from pathlib import Path

import httpx

ROOT = Path(__file__).resolve().parents[3]
TB_URL = "http://localhost:9090"
# Default tenant of a fresh local ThingsBoard CE install (local test credentials).
TB_USER = "tenant@thingsboard.org"
TB_PASSWORD = "tenant"


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


provision = load_module("provision", ROOT / "coreiot" / "provision.py")
sim_nodes = load_module("sim_nodes", ROOT / "tools" / "sim_nodes.py")


def tb_client() -> httpx.Client:
    return provision.login(TB_URL, TB_USER, TB_PASSWORD)


def provision_local(tb: httpx.Client) -> tuple[dict[str, str], dict[str, str]]:
    """Returns (gateway env tokens, device ids by name)."""
    result = provision.provision(tb)
    tokens = {
        "LOCAL_GATEWAY_TOKEN": result["SG-Gateway"]["token"],
        "LOCAL_NODE_A_TOKEN": result["SG-NodeA-Controller"]["token"],
    }
    return tokens, {name: info["id"] for name, info in result.items()}


def wait_for(predicate: Callable[[], object], timeout_s: float, period_s: float = 1.0) -> bool:
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        try:
            if predicate():
                return True
        except httpx.HTTPError:
            pass
        time.sleep(period_s)
    return False
