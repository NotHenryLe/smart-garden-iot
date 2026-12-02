"""Builds the "Smart Garden" dashboard (T11) as ThingsBoard dashboard JSON.

    python coreiot/dashboard.py      # regenerates coreiot/dashboards/smart_garden.json

Entity aliases select devices by device profile, so the same file works on any
ThingsBoard/CoreIOT tenant that ran provision.py (no device ids inside).
Widget base configs come from coreiot/widget_defaults.json (snapshot of the
ThingsBoard 4.2.1 widget types). Control widgets read their state from the
nodes' telemetry instead of calling an RPC: a dashboard that asks a device for
its state times out whenever the device is offline.
"""

from __future__ import annotations

import copy
import json
import uuid
from pathlib import Path
from typing import Any

HERE = Path(__file__).resolve().parent
OUT = HERE / "dashboards" / "smart_garden.json"
TITLE = "Smart Garden"
DEFAULTS = json.loads((HERE / "widget_defaults.json").read_text(encoding="utf-8"))
NS = uuid.UUID("6f1f0c2e-6c5b-4a1e-9b8e-5a7d0c1d2e3f")  # stable ids -> reproducible JSON
COLUMNS = 24

GREEN, RED, BLUE, ORANGE = "#3FA71A", "#D12730", "#2196F3", "#F57C00"


def _id(name: str) -> str:
    return str(uuid.uuid5(NS, name))


ALIASES = {
    "node_a": ("Node A (garden controller)", ["garden-controller"], False),
    "node_b": ("Node B (tank & safety)", ["garden-tank"], False),
    "gateway": ("Gateway", ["garden-gateway"], False),
    "nodes": ("Garden nodes", ["garden-controller", "garden-tank"], True),
}


def _aliases() -> dict[str, Any]:
    out = {}
    for key, (name, profiles, multiple) in ALIASES.items():
        alias_id = _id("alias:" + key)
        out[alias_id] = {
            "id": alias_id,
            "alias": name,
            "filter": {"type": "deviceType", "deviceTypes": profiles, "deviceNameFilter": "", "resolveMultiple": multiple},
        }
    return out


def _alias(key: str) -> str:
    return _id("alias:" + key)


def _ts_key(name: str, label: str, color: str = BLUE, units: str | None = None, decimals: int | None = None) -> dict:
    return {"name": name, "type": "timeseries", "label": label, "color": color, "settings": {},
            "units": units, "decimals": decimals}


def _datasource(alias: str, keys: list[dict]) -> dict:
    return {"type": "entity", "name": "", "entityAliasId": _alias(alias), "dataKeys": keys}


# --- get/set value blocks of the control widgets (full objects: they are merged one level deep) ---


def _get_ts(key: str, default: Any, function: str | None = None) -> dict:
    return {
        "action": "GET_TIME_SERIES",
        "defaultValue": default,
        "executeRpc": {"method": "getState", "requestTimeout": 5000, "requestPersistent": False,
                       "persistentPollingInterval": 1000},
        "getAttribute": {"key": key, "scope": None},
        "getTimeSeries": {"key": key},
        "getAlarmStatus": {"severityList": None, "typeList": None},
        "dataToValue": {"type": "FUNCTION" if function else "NONE", "compareToValue": True,
                        "dataToValueFunction": function or "return data;"},
    }


def _no_disable() -> dict:
    state = _get_ts("state", False)
    state["action"] = "DO_NOTHING"
    return state


def _rpc(method: str, value_type: str = "VALUE", constant: Any = None) -> dict:
    return {
        "action": "EXECUTE_RPC",
        "executeRpc": {"method": method, "requestTimeout": 5000, "requestPersistent": False,
                       "persistentPollingInterval": 1000},
        "setAttribute": {"key": "state", "scope": "SERVER_SCOPE"},
        "putTimeSeries": {"key": "state"},
        "valueToData": {"type": value_type, "constantValue": constant, "valueToDataFunction": "return value;"},
    }


# --- widgets -----------------------------------------------------------------------------------


class Board:
    def __init__(self) -> None:
        self.widgets: dict[str, Any] = {}
        self.layout: dict[str, Any] = {}

    def add(self, name: str, fqn: str, col: int, row: int, size_x: int, size_y: int, config: dict) -> None:
        wid = _id("widget:" + name)
        base = DEFAULTS[fqn]
        cfg = copy.deepcopy(base["defaultConfig"])
        cfg.update(config)
        self.widgets[wid] = {"id": wid, "typeFullFqn": fqn, "type": base["type"], "sizeX": size_x, "sizeY": size_y,
                             "config": cfg, "row": row, "col": col}
        self.layout[wid] = {"sizeX": size_x, "sizeY": size_y, "row": row, "col": col}

    def value_card(self, name, col, row, alias, key, label, icon, color, units=None, decimals=0, w=4, h=3):
        settings = copy.deepcopy(DEFAULTS["system.cards.value_card"]["defaultConfig"]["settings"])
        settings["icon"] = icon
        settings["iconColor"]["color"] = color
        settings["valueFont"]["size"] = 36
        self.add(name, "system.cards.value_card", col, row, w, h, {
            "title": label,
            "datasources": [_datasource(alias, [_ts_key(key, label, color, units, decimals)])],
            "units": units or "", "decimals": decimals, "settings": settings,
        })

    def switch(self, name, col, row, alias, label, icon, initial, on, off, w=6, h=1):
        settings = {
            "initialState": initial, "disabledState": _no_disable(), "onUpdateState": on, "offUpdateState": off,
            "layout": "right", "autoScale": True, "showLabel": True, "label": label, "showIcon": True,
            "icon": icon, "iconSize": 24, "iconSizeUnit": "px", "iconColor": "rgba(0, 0, 0, 0.76)",
            "switchColorOn": GREEN, "switchColorOff": "rgba(84, 105, 255, 0.30)", "showOnLabel": True,
            "onLabel": "On", "showOffLabel": True, "offLabel": "Off",
        }
        self.add(name, "system.single_switch", col, row, w, h, {
            "title": label, "targetDevice": {"type": "entity", "entityAliasId": _alias(alias)}, "settings": settings,
        })

    def slider(self, name, col, row, alias, label, key, method, tick_max, units, icon, w=12, h=2):
        settings = {
            "initialState": _get_ts(key, 0), "valueChange": _rpc(method, "VALUE"), "disabledState": _no_disable(),
            "layout": "default", "autoScale": True, "showValue": True, "valueUnits": units, "valueDecimals": 0,
            "tickMin": 0, "tickMax": tick_max, "showTicks": True, "showTickMarks": True, "tickMarksCount": 5,
            "mainColor": BLUE, "leftIcon": icon, "leftIconSize": 24, "leftIconSizeUnit": "px",
        }
        self.add(name, "system.slider", col, row, w, h, {
            "title": label, "showTitle": True,
            "targetDevice": {"type": "entity", "entityAliasId": _alias(alias)}, "settings": settings,
        })


def build() -> dict[str, Any]:
    b = Board()
    # Row 0: sensor values
    b.value_card("temperature", 0, 0, "node_a", "temperature", "Temperature", "thermostat", ORANGE, "°C", 1)
    b.value_card("humidity", 4, 0, "node_a", "humidity", "Humidity", "water_drop", BLUE, "%")
    b.value_card("soil", 8, 0, "node_a", "soil", "Soil moisture", "grass", GREEN, "%")
    b.value_card("light", 12, 0, "node_a", "light", "Light", "light_mode", "#FBC02D", "%")
    b.value_card("tank", 16, 0, "node_b", "tank_pct", "Water tank", "water", BLUE, "%")
    def status_state(status: str, icon: str, primary: str, secondary: str, background: str) -> dict:
        font = {"family": "Roboto", "style": "normal", "weight": "500", "sizeUnit": "px"}
        disabled_bg = {"type": "color", "color": "#CACACA", "overlay": {"enabled": False, "color": "rgba(255,255,255,0.72)", "blur": 3}}
        return {"showLabel": True, "label": "Flame sensor", "labelFont": {**font, "size": 12, "lineHeight": "16px"},
                "showStatus": True, "status": status, "statusFont": {**font, "size": 10, "lineHeight": "20px"},
                "icon": icon, "iconSize": 32, "iconSizeUnit": "px", "primaryColor": primary, "secondaryColor": secondary,
                "background": {"type": "color", "color": background, "overlay": {"enabled": False, "color": "rgba(255,255,255,0.72)", "blur": 3}},
                "primaryColorDisabled": "rgba(0, 0, 0, 0.38)", "secondaryColorDisabled": "rgba(0, 0, 0, 0.38)",
                "backgroundDisabled": disabled_bg}

    flame_state = {
        "initialState": _get_ts("flame", False), "disabledState": _no_disable(), "layout": "default",
        "onState": status_state("FIRE DETECTED", "mdi:fire-alert", "#fff", "rgba(255, 255, 255, 0.80)", RED),
        "offState": status_state("No flame", "mdi:fire-off", "rgba(0, 0, 0, 0.87)", "rgba(0, 0, 0, 0.54)", "#FFF"),
        "padding": "",
    }
    b.add("flame", "system.status_widget", 20, 0, 4, 3, {
        "title": "Flame", "targetDevice": {"type": "entity", "entityAliasId": _alias("node_b")}, "settings": flame_state,
    })
    # Row 3: switches and the buzzer button
    b.switch("pump", 0, 3, "node_a", "Pump (15 s)", "mdi:water-pump", _get_ts("pump", False),
             _rpc("setPump", "CONSTANT", True), _rpc("setPump", "CONSTANT", False))
    b.switch("grow_light", 6, 3, "node_a", "Grow light", "mdi:lightbulb-on-outline", _get_ts("grow_light", False),
             _rpc("setGrowLight", "CONSTANT", True), _rpc("setGrowLight", "CONSTANT", False))
    b.switch("mode", 12, 3, "node_a", "AUTO mode", "mdi:robot-outline",
             _get_ts("mode", False, "return data === 'auto';"),
             _rpc("setMode", "CONSTANT", "auto"), _rpc("setMode", "CONSTANT", "manual"))
    b.add("buzz", "system.command_button", 18, 3, 6, 1, {
        "title": "Buzzer", "targetDevice": {"type": "entity", "entityAliasId": _alias("node_b")},
        "settings": {
            "appearance": {"type": "outlined", "autoScale": True, "showLabel": True, "label": "Beep (Node B)",
                           "showIcon": True, "icon": "volume_up", "iconSize": 24, "iconSizeUnit": "px",
                           "mainColor": "#3F52DD", "backgroundColor": "#FFFFFF",
                           "customStyle": {"enabled": None, "hovered": None, "pressed": None, "activated": None,
                                           "disabled": None}},
            "onClickState": _rpc("buzz", "CONSTANT", 200), "disabledState": _no_disable(),
        },
    })
    # Row 4: sliders
    b.slider("fan", 0, 4, "node_a", "Fan", "fan", "setFan", 100, "%", "mdi:fan")
    b.slider("shade", 12, 4, "node_b", "Shade (servo)", "shade", "setShade", 180, "°", "mdi:blinds")
    # Row 6: charts
    chart_settings = copy.deepcopy(DEFAULTS["system.time_series_chart"]["defaultConfig"]["settings"])
    b.add("chart_climate", "system.time_series_chart", 0, 6, 12, 5, {
        "title": "Garden (Node A)", "showTitle": True, "settings": chart_settings,
        "useDashboardTimewindow": True, "units": "",
        "datasources": [_datasource("node_a", [
            _ts_key("temperature", "Temperature °C", ORANGE, "°C", 1),
            _ts_key("humidity", "Humidity %", BLUE, "%", 0),
            _ts_key("soil", "Soil moisture %", GREEN, "%", 0),
            _ts_key("light", "Light %", "#FBC02D", "%", 0),
        ])],
    })
    b.add("chart_tank", "system.time_series_chart", 12, 6, 12, 5, {
        "title": "Tank, pump and motion", "showTitle": True, "settings": copy.deepcopy(chart_settings),
        "useDashboardTimewindow": True, "units": "",
        "datasources": [
            _datasource("node_b", [_ts_key("tank_pct", "Tank %", BLUE, "%", 0),
                                   _ts_key("motion_count", "Motion events", "#7B1FA2", None, 0)]),
            _datasource("node_a", [_ts_key("fan", "Fan %", "#607D8B", "%", 0)]),
        ],
    })
    # Row 11: thresholds and alarms
    threshold_keys = [("soil_dry", "Water below (soil %)", "integer", 0, 100),
                      ("fan_on_c", "Fan 50 % above (°C)", "double", 0, 60),
                      ("fan_full_c", "Fan 100 % above (°C)", "double", 0, 60),
                      ("light_low", "Grow light below (light %)", "integer", 0, 100),
                      ("light_from_h", "Grow light from (hour)", "integer", 0, 23),
                      ("light_to_h", "Grow light until (hour, 24 = midnight)", "integer", 0, 24),
                      ("tank_block", "Pump blocked below (tank %)", "integer", 0, 100)]
    key_defaults = {"dataKeyHidden": False, "required": True, "isEditable": "editable", "disabledOnDataKey": "",
                    "appearance": "outline", "subscriptSizing": "fixed", "step": 1, "useCustomIcon": False,
                    "useGetValueFunction": False, "useSetValueFunction": False}
    b.add("thresholds", "system.input_widgets.update_multiple_attributes", 0, 11, 8, 8, {
        "title": "Automation thresholds", "showTitle": True,
        "settings": {"showResultMessage": True, "showActionButtons": True, "updateAllValues": False,
                     "saveButtonLabel": "Save", "resetButtonLabel": "Undo", "showGroupTitle": False,
                     "fieldsAlignment": "column", "fieldsInRow": 1, "columnGap": 10, "rowGap": 5},
        "datasources": [_datasource("node_a", [
            {"name": key, "type": "attribute", "label": label, "color": BLUE,
             "settings": {**key_defaults, "dataKeyType": "shared", "dataKeyValueType": vtype,
                          "minValue": lo, "maxValue": hi}}
            for key, label, vtype, lo, hi in threshold_keys])],
    })
    alarms = copy.deepcopy(DEFAULTS["system.alarm_widgets.alarms_table"]["defaultConfig"])
    alarm_source = alarms["alarmSource"]
    alarm_source.update({"type": "entity", "entityAliasId": _alias("nodes"), "name": ""})
    b.add("alarms", "system.alarm_widgets.alarms_table", 8, 11, 16, 8, {
        "title": "Alarms", "showTitle": True, "alarmSource": alarm_source,
        "alarmStatusList": ["ACTIVE"], "useDashboardTimewindow": False,
        "timewindow": {"realtime": {"timewindowMs": 7 * 24 * 3600 * 1000}},
    })
    # Row 19: gateway and firmware
    b.value_card("nodes_online", 0, 19, "gateway", "nodes_online", "Nodes online", "hub", GREEN)
    b.value_card("buffer_len", 4, 19, "gateway", "buffer_len", "Buffered points", "inventory", ORANGE)
    b.value_card("msgs_up", 8, 19, "gateway", "msgs_up", "Messages up", "upload", BLUE)
    b.value_card("espnow_loss", 12, 19, "node_b", "espnow_loss_pct", "ESP-NOW loss", "wifi_tethering", "#7B1FA2", "%", 1)
    b.value_card("fw", 16, 19, "node_a", "current_fw_version", "Node A firmware", "memory", "#455A64", None, 0)
    b.value_card("sim", 20, 19, "node_a", "sim", "Simulated (Node A)", "science", "#9E9E9E", None, 0)

    return {
        "title": TITLE,
        "configuration": {
            "description": "Smart garden: Node A garden controller, Node B tank & safety, PC gateway (generated by coreiot/dashboard.py)",
            "entityAliases": _aliases(),
            "filters": {},
            "widgets": b.widgets,
            "states": {"default": {"name": TITLE, "root": True, "layouts": {"main": {
                "widgets": b.layout,
                "gridSettings": {"columns": COLUMNS, "margin": 10, "outerMargin": True, "backgroundColor": "#eeeeee",
                                 "backgroundSizeMode": "100%", "autoFillHeight": False, "mobileAutoFillHeight": False,
                                 "mobileRowHeight": 70},
            }}}},
            "timewindow": {"displayValue": "", "selectedTab": 0,
                           "realtime": {"realtimeType": 0, "interval": 10000, "timewindowMs": 3600000},
                           "aggregation": {"type": "NONE", "limit": 25000}},
            "settings": {"stateControllerId": "entity", "showTitle": True, "showDashboardsSelect": True,
                         "showEntitiesSelect": False, "showDashboardTimewindow": True, "showDashboardExport": True,
                         "toolbarAlwaysOpen": True},
        },
    }


if __name__ == "__main__":
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(build(), indent=1, ensure_ascii=False) + "\n", encoding="utf-8")
    print(f"wrote {OUT}")
