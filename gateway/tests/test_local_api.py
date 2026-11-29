import json

from smart_gateway import local_api


def test_local_parse_topic():
    assert local_api.parse_topic("garden/node-b/cmd/resp") == ("node-b", "cmd/resp")
    assert local_api.parse_topic("garden/node-a/telemetry") == ("node-a", "telemetry")
    assert local_api.parse_topic("garden/node-a/fw_state") == ("node-a", "fw_state")
    assert local_api.parse_topic("garden/node-a/status") == ("node-a", "status")
    assert local_api.parse_topic("garden/node-a/event") == ("node-a", "event")
    assert local_api.parse_topic("other/x") is None
    assert local_api.parse_topic("garden/node-a/cmd") is None
    assert local_api.parse_topic("garden/node-a/unknown") is None


def test_cmd_message():
    m = local_api.cmd("node-b", 7, "setShade", {"angle": 90})
    assert m.topic == "garden/node-b/cmd"
    assert json.loads(m.payload) == {"id": 7, "method": "setShade", "params": {"angle": 90}}
    assert m.retain is False


def test_local_config_is_retained():
    m = local_api.config({"soil_dry": 40})
    assert m.topic == "garden/node-a/config"
    assert json.loads(m.payload) == {"soil_dry": 40}
    assert m.retain is True


def test_ota_message():
    m = local_api.ota("http://192.168.1.10:8080/fw/a.bin", "1.1.0", "abc")
    assert m.topic == "garden/node-a/ota"
    assert json.loads(m.payload) == {"url": "http://192.168.1.10:8080/fw/a.bin", "version": "1.1.0", "md5": "abc"}
