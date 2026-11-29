from pathlib import Path

import pytest

from smart_gateway.config import ConfigError, load_config

YAML = """
target: coreiot
targets:
  coreiot:
    host: app.coreiot.io
    mqtt_port: 1883
    http_base: https://app.coreiot.io
    token_env: COREIOT_GATEWAY_TOKEN
    node_a_token_env: COREIOT_NODE_A_TOKEN
  local:
    host: localhost
    mqtt_port: 1884
    http_base: http://localhost:9090
    token_env: LOCAL_GATEWAY_TOKEN
    node_a_token_env: LOCAL_NODE_A_TOKEN
local_broker:
  host: localhost
  port: 1885
http_port: 8080
public_host: null
nodes:
  node-a: {device_name: SG-NodeA-Controller, device_type: garden-controller}
  node-b: {device_name: SG-NodeB-Tank, device_type: garden-tank}
buffer_path: data/buffer.sqlite
fw_dir: fw
rpc_timeout_s: 10
stats_interval_s: 10
node_offline_s: 30
"""


def write_yaml(tmp_path: Path) -> Path:
    p = tmp_path / "config.yaml"
    p.write_text(YAML, encoding="utf-8")
    return p


def test_load_config_local_target(tmp_path):
    cfg = load_config(write_yaml(tmp_path), {"LOCAL_GATEWAY_TOKEN": "tok"}, target="local")
    assert cfg.cloud.name == "local"
    assert cfg.cloud.mqtt_port == 1884
    assert cfg.cloud.gateway_token == "tok"
    assert cfg.cloud.node_a_token is None
    assert cfg.local_port == 1885
    assert cfg.nodes["node-b"].device_name == "SG-NodeB-Tank"
    assert cfg.buffer_path == tmp_path / "data" / "buffer.sqlite"
    assert cfg.fw_dir == tmp_path / "fw"
    assert cfg.rpc_timeout_s == 10


def test_load_config_default_target_and_node_token(tmp_path):
    env = {"COREIOT_GATEWAY_TOKEN": "g", "COREIOT_NODE_A_TOKEN": "a"}
    cfg = load_config(write_yaml(tmp_path), env)
    assert cfg.cloud.name == "coreiot"
    assert cfg.cloud.host == "app.coreiot.io"
    assert cfg.cloud.node_a_token == "a"


def test_load_config_missing_token(tmp_path):
    with pytest.raises(ConfigError, match="COREIOT_GATEWAY_TOKEN"):
        load_config(write_yaml(tmp_path), {})


def test_load_config_unknown_target(tmp_path):
    with pytest.raises(ConfigError, match="mars"):
        load_config(write_yaml(tmp_path), {"X": "y"}, target="mars")
