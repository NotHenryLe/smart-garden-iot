import json

import pytest

from smart_gateway import tb_api


def test_telemetry_groups_points_by_device():
    m = tb_api.telemetry({"SG-NodeA-Controller": [(1700000000000, {"temperature": 29.1})]})
    assert m.topic == "v1/gateway/telemetry"
    assert json.loads(m.payload) == {
        "SG-NodeA-Controller": [{"ts": 1700000000000, "values": {"temperature": 29.1}}]
    }


def test_connect_and_disconnect():
    m = tb_api.connect("SG-NodeA-Controller", "garden-controller")
    assert m.topic == "v1/gateway/connect"
    assert json.loads(m.payload) == {"device": "SG-NodeA-Controller", "type": "garden-controller"}
    m = tb_api.disconnect("SG-NodeA-Controller")
    assert m.topic == "v1/gateway/disconnect"
    assert json.loads(m.payload) == {"device": "SG-NodeA-Controller"}


def test_attributes_and_request():
    m = tb_api.attributes("SG-NodeA-Controller", {"current_fw_version": "1.0.0"})
    assert m.topic == "v1/gateway/attributes"
    assert json.loads(m.payload) == {"SG-NodeA-Controller": {"current_fw_version": "1.0.0"}}
    m = tb_api.attr_request(3, "SG-NodeA-Controller", ["soil_dry", "fan_on_c"])
    assert m.topic == "v1/gateway/attributes/request"
    assert json.loads(m.payload) == {
        "id": 3,
        "device": "SG-NodeA-Controller",
        "client": False,
        "keys": ["soil_dry", "fan_on_c"],
    }


def test_parse_rpc():
    r = tb_api.parse_rpc(
        b'{"device":"SG-NodeA-Controller","data":{"id":5,"method":"setPump","params":{"on":true,"duration":15}}}'
    )
    assert (r.device, r.id, r.method, r.params) == ("SG-NodeA-Controller", 5, "setPump", {"on": True, "duration": 15})


def test_parse_rpc_without_params():
    r = tb_api.parse_rpc(b'{"device":"SG-NodeA-Controller","data":{"id":6,"method":"getState"}}')
    assert r.params == {}


@pytest.mark.parametrize("payload", [b"{}", b"nope", b'{"device":"X","data":{"method":"m"}}', b"[]"])
def test_parse_rpc_rejects_garbage(payload):
    with pytest.raises(tb_api.ProtocolError):
        tb_api.parse_rpc(payload)


def test_rpc_reply_shape():
    m = tb_api.rpc_reply("SG-NodeA-Controller", 5, {"ok": True})
    assert m.topic == "v1/gateway/rpc"
    assert json.loads(m.payload) == {"device": "SG-NodeA-Controller", "id": 5, "data": {"ok": True}}


def test_parse_attr_update():
    u = tb_api.parse_attr_update(b'{"device":"SG-NodeA-Controller","data":{"soil_dry":30}}')
    assert (u.device, u.values) == ("SG-NodeA-Controller", {"soil_dry": 30})


def test_attr_response_single_and_multi():
    r = tb_api.parse_attr_response(b'{"id":1,"device":"X","value":3}')
    assert (r.req_id, r.device, r.values) == (1, "X", {"value": 3})
    r = tb_api.parse_attr_response(b'{"id":2,"device":"X","values":{"a":1}}')
    assert (r.req_id, r.device, r.values) == (2, "X", {"a": 1})


def test_me_messages():
    assert tb_api.me_telemetry({"nodes_online": 2}).topic == "v1/devices/me/telemetry"
    assert tb_api.me_attributes({"devices": []}).topic == "v1/devices/me/attributes"
    m = tb_api.me_rpc_response("17", {"devices": ["A"]})
    assert m.topic == "v1/devices/me/rpc/response/17"
    assert json.loads(m.payload) == {"devices": ["A"]}
    assert tb_api.ME_RPC_REQUEST == "v1/devices/me/rpc/request/+"
