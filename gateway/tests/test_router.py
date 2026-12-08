import json

import pytest

from smart_gateway.router import Router

from .conftest import make_config

A = "SG-NodeA-Controller"
B = "SG-NodeB-Tank"


@pytest.fixture
def router(local, cloud, buffer, events, clock):
    return Router(make_config(), local, cloud, buffer, events, clock)


@pytest.fixture
def online_router(router, cloud):
    router.on_cloud_connected()
    cloud.clear()
    return router


def feed(router, node="node-a", body=None):
    payload = body if body is not None else {"temperature": 29.1, "soil": 41}
    router.on_local_message(f"garden/{node}/telemetry", json.dumps(payload).encode())


def feed_node_a_telemetry(router):
    feed(router, "node-a")


def event_kinds(events):
    return [e.kind for e in events.recent(100)]


# --- telemetry -------------------------------------------------------------


def test_first_telemetry_connects_device(online_router, cloud, events):
    feed(online_router)
    assert cloud.messages[0][0] == "v1/gateway/connect"
    assert cloud.last("v1/gateway/connect") == {"device": A, "type": "garden-controller"}
    assert "online" in event_kinds(events)
    feed(online_router)
    assert len(cloud.all("v1/gateway/connect")) == 1


def test_telemetry_published_when_online(online_router, cloud, clock):
    feed(online_router, body={"ts": 1764400000123, "temperature": 29.1})
    assert cloud.last("v1/gateway/telemetry") == {A: [{"ts": 1764400000123, "values": {"temperature": 29.1}}]}
    feed(online_router, body={"soil": 40})
    assert cloud.last("v1/gateway/telemetry") == {A: [{"ts": int(clock() * 1000), "values": {"soil": 40}}]}


def test_telemetry_buffered_when_offline(router, cloud, buffer):
    feed(router)
    assert cloud.all("v1/gateway/telemetry") == []
    assert len(buffer) == 1


def test_flush_after_reconnect_oldest_first(router, cloud, buffer, clock):
    feed(router, body={"ts": 1, "soil": 1})
    feed(router, "node-b", body={"ts": 2, "tank_pct": 50})
    feed(router, body={"ts": 3, "soil": 3})
    router.on_cloud_connected()
    router.tick()
    msg = cloud.last("v1/gateway/telemetry")
    assert msg == {
        A: [{"ts": 1, "values": {"soil": 1}}, {"ts": 3, "values": {"soil": 3}}],
        B: [{"ts": 2, "values": {"tank_pct": 50}}],
    }
    assert len(buffer) == 0


def test_flush_limits_batch_to_100(router, cloud, buffer):
    for i in range(150):
        feed(router, body={"ts": i, "soil": i})
    router.on_cloud_connected()
    router.tick()
    assert len(cloud.last("v1/gateway/telemetry")[A]) == 100
    assert len(buffer) == 50
    router.tick()
    assert len(buffer) == 0


def test_live_points_queue_behind_buffer(router, cloud, buffer):
    feed(router, body={"ts": 1, "soil": 1})
    router.on_cloud_connected()
    feed(router, body={"ts": 2, "soil": 2})  # arrives before the flush
    assert cloud.all("v1/gateway/telemetry") == []
    router.tick()
    assert [p["ts"] for p in cloud.last("v1/gateway/telemetry")[A]] == [1, 2]


def test_flush_keeps_points_when_publish_fails(router, cloud, buffer):
    feed(router, body={"ts": 1, "soil": 1})
    router.on_cloud_connected()
    cloud.ok = False
    router.tick()
    assert len(buffer) == 1
    cloud.ok = True
    router.tick()
    assert len(buffer) == 0


def test_failed_live_publish_goes_to_buffer(online_router, cloud, buffer):
    feed(online_router)
    cloud.ok = False
    feed(online_router, body={"ts": 5, "soil": 5})
    assert len(buffer) == 1


# --- node presence -----------------------------------------------------------


def test_lwt_disconnects_device(online_router, cloud, events):
    feed(online_router)
    online_router.on_local_message("garden/node-a/status", b'{"online":false}')
    assert cloud.last("v1/gateway/disconnect") == {"device": A}
    assert "offline" in event_kinds(events)
    assert online_router.snapshot()["nodes"]["node-a"]["online"] is False


def test_silence_marks_node_offline(online_router, cloud, clock):
    feed(online_router)
    clock.advance(29)
    online_router.tick()
    assert cloud.all("v1/gateway/disconnect") == []
    clock.advance(2)
    online_router.tick()
    assert cloud.last("v1/gateway/disconnect") == {"device": A}


def test_status_reports_firmware_version(online_router, cloud):
    seen = []
    online_router.node_status_hook = lambda node, status: seen.append((node, status))
    online_router.on_local_message(
        "garden/node-a/status", b'{"online":true,"fw":"1.0.0","fw_title":"garden-node-a","ip":"192.168.1.23"}'
    )
    assert cloud.last("v1/gateway/connect") == {"device": A, "type": "garden-controller"}
    values = cloud.last("v1/gateway/telemetry")[A][0]["values"]
    assert values == {"current_fw_version": "1.0.0", "current_fw_title": "garden-node-a"}
    assert seen == [("node-a", {"online": True, "fw": "1.0.0", "fw_title": "garden-node-a", "ip": "192.168.1.23"})]


# --- RPC ---------------------------------------------------------------------


def cloud_rpc(router, rpc_id, method="setPump", params=None, device=A):
    body = {"device": device, "data": {"id": rpc_id, "method": method, "params": params or {}}}
    router.on_cloud_message("v1/gateway/rpc", json.dumps(body).encode())


def test_rpc_routed_to_node_and_reply_relayed(online_router, local, cloud):
    feed(online_router)
    cloud_rpc(online_router, 42, "setPump", {"on": True, "duration": 15})
    cmd = local.last("garden/node-a/cmd")
    assert cmd == {"id": 1, "method": "setPump", "params": {"on": True, "duration": 15}}
    online_router.on_local_message("garden/node-a/cmd/resp", b'{"id":1,"ok":false,"error":"tank_low"}')
    assert cloud.last("v1/gateway/rpc") == {"device": A, "id": 42, "data": {"ok": False, "error": "tank_low"}}
    cloud_rpc(online_router, 43, "getState")
    assert local.last("garden/node-a/cmd")["id"] == 2


def test_rpc_for_node_b_goes_to_node_b_topic(online_router, local):
    feed(online_router, "node-b", {"tank_pct": 50})
    cloud_rpc(online_router, 7, "setShade", {"angle": 90}, device=B)
    assert local.last("garden/node-b/cmd")["method"] == "setShade"


def test_rpc_to_offline_node_fails_fast(online_router, local, cloud):
    cloud_rpc(online_router, 5)
    assert cloud.last("v1/gateway/rpc") == {"device": A, "id": 5, "data": {"ok": False, "error": "node offline"}}
    assert local.all("garden/node-a/cmd") == []


def test_rpc_to_unknown_device(online_router, cloud):
    cloud_rpc(online_router, 6, device="Somebody-Else")
    assert cloud.last("v1/gateway/rpc")["data"] == {"ok": False, "error": "unknown device"}


def test_rpc_timeout_replies_error(online_router, cloud, clock, events):
    feed_node_a_telemetry(online_router)
    online_router.on_cloud_message(
        "v1/gateway/rpc", b'{"device":"SG-NodeA-Controller","data":{"id":9,"method":"getState","params":{}}}'
    )
    clock.advance(10.1)
    online_router.tick()
    reply = json.loads(json.dumps(cloud.last("v1/gateway/rpc")))
    assert reply == {"device": A, "id": 9, "data": {"ok": False, "error": "timeout"}}
    assert "rpc_timeout" in event_kinds(events)
    assert online_router.snapshot()["pending_rpcs"] == 0


def test_duplicate_reply_ignored(online_router, local, cloud, clock):
    feed(online_router)
    cloud_rpc(online_router, 11)
    online_router.on_local_message("garden/node-a/cmd/resp", b'{"id":1,"ok":true}')
    online_router.on_local_message("garden/node-a/cmd/resp", b'{"id":1,"ok":true}')
    assert len(cloud.all("v1/gateway/rpc")) == 1
    clock.advance(11)
    online_router.tick()
    assert len(cloud.all("v1/gateway/rpc")) == 1


def test_local_command_uses_same_id_space(online_router, local, cloud, events):
    feed(online_router)
    cloud_rpc(online_router, 1)
    cmd_id = online_router.send_local_command("node-a", "setFan", {"level": 60})
    assert cmd_id == 2
    assert local.last("garden/node-a/cmd") == {"id": 2, "method": "setFan", "params": {"level": 60}}
    online_router.on_local_message("garden/node-a/cmd/resp", b'{"id":2,"ok":true}')
    assert len(cloud.all("v1/gateway/rpc")) == 0
    assert "local_cmd" in event_kinds(events)
    with pytest.raises(KeyError):
        online_router.send_local_command("node-z", "getState", {})


def test_gateway_rpc_list_devices(online_router, cloud):
    feed(online_router)
    feed(online_router, "node-b", {"tank_pct": 40})
    online_router.on_cloud_message("v1/devices/me/rpc/request/17", b'{"method":"listDevices","params":{}}')
    assert cloud.last("v1/devices/me/rpc/response/17") == {"devices": [A, B]}


def test_gateway_rpc_resync_config(online_router, cloud):
    online_router.on_cloud_message("v1/devices/me/rpc/request/3", b'{"method":"resyncConfig","params":{}}')
    assert cloud.last("v1/gateway/attributes/request")["device"] == A
    assert cloud.last("v1/devices/me/rpc/response/3") == {"ok": True}


# --- attributes / config sync ------------------------------------------------


def test_threshold_update_pushed_retained(online_router, local):
    online_router.on_cloud_message(
        "v1/gateway/attributes", b'{"device":"SG-NodeA-Controller","data":{"soil_dry":30,"colour":"x"}}'
    )
    assert local.last("garden/node-a/config") == {"soil_dry": 30}
    assert local.last_retain("garden/node-a/config") is True
    online_router.on_cloud_message("v1/devices/me/attributes", b'{"report_interval_s":20}')
    assert local.last("garden/node-a/config") == {"soil_dry": 30, "report_interval_s": 20}


def test_attribute_response_updates_config(online_router, local, cloud):
    online_router.on_cloud_connected()
    req = cloud.last("v1/gateway/attributes/request")
    body = {"id": req["id"], "device": A, "values": {"soil_dry": 33, "fan_on_c": 31.5}}
    online_router.on_cloud_message("v1/gateway/attributes/response", json.dumps(body).encode())
    assert local.last("garden/node-a/config") == {"soil_dry": 33, "fan_on_c": 31.5}


def test_fw_attributes_go_to_ota_hook(online_router, local):
    seen = []
    online_router.ota_hook = lambda device, attrs: seen.append((device, attrs))
    online_router.on_cloud_message(
        "v1/gateway/attributes",
        b'{"device":"SG-NodeA-Controller","data":{"fw_title":"garden-node-a","fw_version":"1.1.0","soil_dry":31}}',
    )
    assert seen == [(A, {"fw_title": "garden-node-a", "fw_version": "1.1.0"})]
    assert local.last("garden/node-a/config") == {"soil_dry": 31}


def test_attribute_response_fw_keys_go_to_ota_hook(online_router, local, cloud):
    seen = []
    online_router.ota_hook = lambda device, attrs: seen.append((device, attrs))
    online_router.on_cloud_connected()
    req = cloud.last("v1/gateway/attributes/request")
    body = {"id": req["id"], "device": A, "values": {"soil_dry": 33, "fw_title": "garden-node-a", "fw_version": "1.2.0"}}
    online_router.on_cloud_message("v1/gateway/attributes/response", json.dumps(body).encode())
    assert seen == [(A, {"fw_title": "garden-node-a", "fw_version": "1.2.0"})]
    assert local.last("garden/node-a/config") == {"soil_dry": 33}


def test_connect_requests_shared_attributes(router, cloud):
    feed(router)
    router.on_cloud_connected()
    topics = [t for t, _, _ in cloud.messages]
    assert topics.index("v1/gateway/connect") < topics.index("v1/gateway/attributes/request")
    req = cloud.last("v1/gateway/attributes/request")
    assert req["device"] == A
    assert set(req["keys"]) == {"soil_dry", "fan_on_c", "fan_full_c", "light_low", "light_from_h", "light_to_h",
                                "tank_block", "pump_max_s", "auto_min_interval_s",
                                "fw_title", "fw_version", "fw_size", "fw_checksum", "fw_checksum_algorithm"}
    assert cloud.last("v1/devices/me/attributes") == {"devices": [A], "target": "local", "gateway_version": "1.0.0"}


def test_device_list_attribute_follows_changes(online_router, cloud):
    feed(online_router)
    assert cloud.last("v1/devices/me/attributes")["devices"] == [A]
    feed(online_router, "node-b", {"tank_pct": 1})
    assert cloud.last("v1/devices/me/attributes")["devices"] == [A, B]


# --- stats, robustness, listeners ----------------------------------------------


def test_stats_every_interval(online_router, cloud, clock):
    feed(online_router)
    online_router.tick()
    assert cloud.all("v1/devices/me/telemetry") == []
    clock.advance(10)
    online_router.tick()
    stats = cloud.last("v1/devices/me/telemetry")
    assert stats["nodes_online"] == 1
    assert stats["buffer_len"] == 0
    assert stats["msgs_up"] >= 1
    assert set(stats) == {"nodes_online", "msgs_up", "msgs_down", "buffer_len", "uptime_s"}


def test_bad_payload_logged_not_raised(online_router, events):
    online_router.on_local_message("garden/node-a/telemetry", b"not json")
    online_router.on_local_message("garden/node-a/telemetry", b"[1,2]")
    online_router.on_local_message("garden/node-z/telemetry", b"{}")
    online_router.on_cloud_message("v1/gateway/rpc", b"garbage")
    assert event_kinds(events).count("bad_payload") >= 3


def test_fw_state_goes_to_hook(online_router):
    seen = []
    online_router.fw_state_hook = lambda node, payload: seen.append((node, payload))
    online_router.on_local_message("garden/node-a/fw_state", b'{"fw_state":"UPDATING"}')
    assert seen == [("node-a", {"fw_state": "UPDATING"})]


def test_report_device_telemetry(online_router, cloud, clock):
    online_router.report_device_telemetry(A, {"fw_state": "DOWNLOADING"})
    assert cloud.last("v1/gateway/telemetry") == {A: [{"ts": int(clock() * 1000), "values": {"fw_state": "DOWNLOADING"}}]}


def test_reported_telemetry_shows_on_local_page(online_router):
    seen = []
    online_router.add_listener(seen.append)
    online_router.report_device_telemetry(A, {"fw_state": "VERIFIED"})
    assert online_router.snapshot()["nodes"]["node-a"]["telemetry"]["fw_state"] == "VERIFIED"
    assert seen[-1]["nodes"]["node-a"]["telemetry"]["fw_state"] == "VERIFIED"


def test_log_event_is_public(online_router, events):
    online_router.log_event("ota", A, "VERIFIED garden-node-a 1.2.0")
    assert events.recent(1)[0].kind == "ota"
    assert events.recent(1)[0].message == "VERIFIED garden-node-a 1.2.0"


def test_listeners_receive_snapshots(online_router):
    snaps = []
    online_router.add_listener(snaps.append)
    feed(online_router)
    assert snaps and snaps[-1]["nodes"]["node-a"]["telemetry"]["soil"] == 41
    snap = snaps[-1]
    assert snap["cloud_connected"] is True
    assert snap["target"] == "local"
    assert snap["nodes"]["node-a"]["device"] == A
    assert set(snap["stats"]) == {"msgs_up", "msgs_down", "buffer_len", "uptime_s"}


def test_sim_key_forwarded_and_cleared(online_router, cloud):
    # Node A always sends "sim" (empty = all sensors real) so CoreIOT's latest value is right.
    snaps = []
    online_router.add_listener(snaps.append)
    feed(online_router, body={"ts": 5, "soil": 30, "sim": "soil,light"})
    assert cloud.last("v1/gateway/telemetry") == {A: [{"ts": 5, "values": {"soil": 30, "sim": "soil,light"}}]}
    feed(online_router, body={"ts": 6, "soil": 31, "sim": ""})
    assert cloud.last("v1/gateway/telemetry") == {A: [{"ts": 6, "values": {"soil": 31, "sim": ""}}]}
    assert snaps[-1]["nodes"]["node-a"]["telemetry"]["sim"] == ""
