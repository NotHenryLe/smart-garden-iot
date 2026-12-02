"""The generated Smart Garden dashboard matches the firmware's message contract."""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import dashboard  # noqa: E402

# Telemetry keys the nodes publish (firmware/lib/garden_msgs) and the gateway adds.
NODE_A_KEYS = {"temperature", "humidity", "light", "soil", "tank_pct", "pump", "pump_ready", "fan",
               "grow_light", "mode", "rssi", "last_deny", "sensor_error", "sim",
               "current_fw_version", "current_fw_title", "fw_state"}
NODE_B_KEYS = {"tank_pct", "tank_cm", "motion", "motion_count", "shade", "espnow_loss_pct", "espnow_rx",
               "espnow_lost", "flame", "flame_raw", "air_mv", "air_ratio", "sensor_error", "sim"}
GATEWAY_KEYS = {"nodes_online", "msgs_up", "msgs_down", "buffer_len", "uptime_s"}
THRESHOLDS = {"soil_dry", "fan_on_c", "fan_full_c", "light_low", "light_from_h", "light_to_h", "tank_block"}
RPC_METHODS = {"node-a": {"setPump", "setFan", "setGrowLight", "setMode"}, "node-b": {"setShade", "buzz"}}


def build():
    return dashboard.build()


def aliases(d):
    return d["configuration"]["entityAliases"]


def alias_profile(d, alias_id):
    return aliases(d)[alias_id]["filter"]["deviceTypes"][0]


def widgets(d):
    return list(d["configuration"]["widgets"].values())


def control_widgets(d):
    return [w for w in widgets(d) if w["type"] == "rpc"]


def node_of(d, alias_id):
    flt = aliases(d)[alias_id]["filter"]
    if flt["resolveMultiple"]:
        return "nodes"
    return {"garden-controller": "node-a", "garden-tank": "node-b", "garden-gateway": "gateway"}[flt["deviceTypes"][0]]


def test_aliases_select_devices_by_profile():
    d = build()
    single = sorted(a["filter"]["deviceTypes"][0] for a in aliases(d).values() if not a["filter"]["resolveMultiple"])
    assert single == ["garden-controller", "garden-gateway", "garden-tank"]
    (multi,) = [a for a in aliases(d).values() if a["filter"]["resolveMultiple"]]
    assert sorted(multi["filter"]["deviceTypes"]) == ["garden-controller", "garden-tank"]
    for a in aliases(d).values():
        assert a["filter"]["type"] == "deviceType"
        assert a["filter"]["deviceNameFilter"] == ""


def test_displayed_keys_exist_in_the_firmware_contract():
    d = build()
    allowed = {"node-a": NODE_A_KEYS, "node-b": NODE_B_KEYS, "gateway": GATEWAY_KEYS}
    for w in widgets(d):
        for ds in w["config"].get("datasources", []):
            node = node_of(d, ds["entityAliasId"])
            for key in ds["dataKeys"]:
                if key["type"] == "timeseries":
                    assert key["name"] in allowed[node], (w["config"]["title"], key["name"])


def test_controls_use_firmware_rpc_methods_on_the_right_node():
    d = build()
    seen = set()
    for w in control_widgets(d):
        node = node_of(d, w["config"]["targetDevice"]["entityAliasId"])
        s = w["config"]["settings"]
        for state in ("onUpdateState", "offUpdateState", "valueChange", "onClickState"):
            if state in s:
                assert s[state]["action"] == "EXECUTE_RPC"
                method = s[state]["executeRpc"]["method"]
                assert method in RPC_METHODS[node], (w["config"]["title"], method)
                seen.add(method)
    assert seen == RPC_METHODS["node-a"] | RPC_METHODS["node-b"]


def test_control_initial_state_reads_telemetry_not_rpc():
    d = build()
    stateful = [w for w in control_widgets(d) if "initialState" in w["config"]["settings"]]
    assert len(stateful) == 6  # 3 switches, 2 sliders, flame status (the buzzer button has no state)
    for w in stateful:
        initial = w["config"]["settings"]["initialState"]
        assert initial["action"] == "GET_TIME_SERIES", w["config"]["title"]
        node = node_of(d, w["config"]["targetDevice"]["entityAliasId"])
        assert initial["getTimeSeries"]["key"] in (NODE_A_KEYS if node == "node-a" else NODE_B_KEYS)


def test_mode_switch_sends_auto_and_manual():
    d = build()
    (mode,) = [w for w in control_widgets(d) if w["config"]["settings"].get("onUpdateState", {})
               .get("executeRpc", {}).get("method") == "setMode"]
    s = mode["config"]["settings"]
    assert s["onUpdateState"]["valueToData"] == {**s["onUpdateState"]["valueToData"], "type": "CONSTANT", "constantValue": "auto"}
    assert s["offUpdateState"]["valueToData"]["constantValue"] == "manual"
    assert s["initialState"]["dataToValue"]["type"] == "FUNCTION"
    assert "'auto'" in s["initialState"]["dataToValue"]["dataToValueFunction"]


def test_sliders_cover_the_firmware_ranges():
    d = build()
    ranges = {}
    for w in control_widgets(d):
        s = w["config"]["settings"]
        if "valueChange" in s:
            ranges[s["valueChange"]["executeRpc"]["method"]] = (s["tickMin"], s["tickMax"])
    assert ranges == {"setFan": (0, 100), "setShade": (0, 180)}


def test_threshold_editor_writes_node_a_shared_attributes():
    d = build()
    (editor,) = [w for w in widgets(d) if w["typeFullFqn"] == "system.input_widgets.update_multiple_attributes"]
    (ds,) = editor["config"]["datasources"]
    assert node_of(d, ds["entityAliasId"]) == "node-a"
    assert {k["name"] for k in ds["dataKeys"]} == THRESHOLDS
    for k in ds["dataKeys"]:
        assert k["type"] == "attribute"
        assert k["settings"]["dataKeyType"] == "shared"


def test_alarm_table_covers_both_nodes():
    d = build()
    (table,) = [w for w in widgets(d) if w["typeFullFqn"] == "system.alarm_widgets.alarms_table"]
    source = table["config"]["alarmSource"]
    assert source["type"] == "entity"
    flt = aliases(d)[source["entityAliasId"]]["filter"]
    assert sorted(flt["deviceTypes"]) == ["garden-controller", "garden-tank"]
    assert flt["resolveMultiple"] is True


def test_layout_matches_widgets_and_fits_the_grid():
    d = build()
    state = d["configuration"]["states"]["default"]
    layout = state["layouts"]["main"]
    columns = layout["gridSettings"]["columns"]
    assert set(layout["widgets"]) == set(d["configuration"]["widgets"])
    for pos in layout["widgets"].values():
        assert pos["col"] + pos["sizeX"] <= columns


def test_committed_json_matches_builder():
    committed = json.loads(dashboard.OUT.read_text(encoding="utf-8"))
    assert committed == build()


def test_status_and_button_widgets_have_their_required_nested_settings():
    # Rendering failed on 02/12 ("Cannot read properties of undefined") without these.
    d = build()
    (status,) = [w for w in widgets(d) if w["typeFullFqn"] == "system.status_widget"]
    for state in ("onState", "offState"):
        s = status["config"]["settings"][state]
        for key in ("labelFont", "statusFont", "background", "backgroundDisabled",
                    "primaryColorDisabled", "secondaryColorDisabled"):
            assert key in s, (state, key)
        assert s["backgroundDisabled"]["type"] == "color"
    (button,) = [w for w in widgets(d) if w["typeFullFqn"] == "system.command_button"]
    appearance = button["config"]["settings"]["appearance"]
    assert set(appearance["customStyle"]) == {"enabled", "hovered", "pressed", "activated", "disabled"}
    assert appearance["mainColor"] and appearance["backgroundColor"]
