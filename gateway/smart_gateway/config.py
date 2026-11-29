"""Gateway configuration: non-secret settings from config.yaml, tokens from the environment."""

from __future__ import annotations

from collections.abc import Mapping
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import yaml


class ConfigError(Exception):
    pass


@dataclass(frozen=True)
class NodeSpec:
    device_name: str
    device_type: str


@dataclass(frozen=True)
class CloudTarget:
    name: str
    host: str
    mqtt_port: int
    http_base: str
    gateway_token: str
    node_a_token: str | None


@dataclass(frozen=True)
class GatewayConfig:
    cloud: CloudTarget
    local_host: str
    local_port: int
    http_port: int
    public_host: str | None
    nodes: dict[str, NodeSpec]
    buffer_path: Path
    fw_dir: Path
    rpc_timeout_s: float = 10
    stats_interval_s: float = 10
    node_offline_s: float = 30

    def device_of(self, node: str) -> str | None:
        spec = self.nodes.get(node)
        return spec.device_name if spec else None

    def node_of(self, device: str) -> str | None:
        return next((node for node, spec in self.nodes.items() if spec.device_name == device), None)


def _require(section: Mapping[str, Any], key: str, where: str) -> Any:
    if key not in section:
        raise ConfigError(f"missing '{key}' in {where}")
    return section[key]


def load_config(yaml_path: Path, env: Mapping[str, str], target: str | None = None) -> GatewayConfig:
    yaml_path = Path(yaml_path)
    raw = yaml.safe_load(yaml_path.read_text(encoding="utf-8")) or {}
    base = yaml_path.parent

    name = target or raw.get("target", "coreiot")
    targets = _require(raw, "targets", str(yaml_path))
    if name not in targets:
        raise ConfigError(f"unknown target '{name}' (known: {', '.join(targets)})")
    t = targets[name]
    token_env = _require(t, "token_env", f"targets.{name}")
    token = env.get(token_env)
    if not token:
        raise ConfigError(f"environment variable {token_env} (gateway access token for '{name}') is not set")
    node_a_env = t.get("node_a_token_env")
    cloud = CloudTarget(
        name=name,
        host=_require(t, "host", f"targets.{name}"),
        mqtt_port=int(_require(t, "mqtt_port", f"targets.{name}")),
        http_base=str(_require(t, "http_base", f"targets.{name}")).rstrip("/"),
        gateway_token=token,
        node_a_token=env.get(node_a_env) or None if node_a_env else None,
    )

    broker = raw.get("local_broker", {})
    nodes = {
        node: NodeSpec(device_name=spec["device_name"], device_type=spec["device_type"])
        for node, spec in _require(raw, "nodes", str(yaml_path)).items()
    }
    return GatewayConfig(
        cloud=cloud,
        local_host=broker.get("host", "localhost"),
        local_port=int(broker.get("port", 1885)),
        http_port=int(raw.get("http_port", 8080)),
        public_host=raw.get("public_host"),
        nodes=nodes,
        buffer_path=base / raw.get("buffer_path", "data/buffer.sqlite"),
        fw_dir=base / raw.get("fw_dir", "fw"),
        rpc_timeout_s=float(raw.get("rpc_timeout_s", 10)),
        stats_interval_s=float(raw.get("stats_interval_s", 10)),
        node_offline_s=float(raw.get("node_offline_s", 30)),
    )
