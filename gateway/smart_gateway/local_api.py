"""Local MQTT contract between the nodes and the gateway (topics garden/<node>/...).

The payload formats are defined by the firmware library garden_msgs (firmware/lib).
"""

from __future__ import annotations

import json
from typing import Any

from .tb_api import Msg

PREFIX = "garden"
# Message kinds the gateway receives from the nodes.
INBOUND_KINDS = ("telemetry", "event", "status", "cmd/resp", "fw_state")
# Subscriptions on the local broker.
SUBSCRIPTIONS = [f"{PREFIX}/+/{kind}" for kind in INBOUND_KINDS]


def _msg(topic: str, body: Any, retain: bool = False) -> Msg:
    return Msg(topic, json.dumps(body, separators=(",", ":")).encode(), retain)


def parse_topic(topic: str) -> tuple[str, str] | None:
    """Returns (node, kind) for an inbound topic, None for anything else."""
    parts = topic.split("/", 2)
    if len(parts) != 3 or parts[0] != PREFIX or parts[2] not in INBOUND_KINDS:
        return None
    return parts[1], parts[2]


def cmd(node: str, cmd_id: int, method: str, params: Any) -> Msg:
    return _msg(f"{PREFIX}/{node}/cmd", {"id": cmd_id, "method": method, "params": params})


def config(values: dict[str, Any]) -> Msg:
    return _msg(f"{PREFIX}/node-a/config", values, retain=True)


def ota(url: str, version: str, md5: str) -> Msg:
    return _msg(f"{PREFIX}/node-a/ota", {"url": url, "version": version, "md5": md5})
