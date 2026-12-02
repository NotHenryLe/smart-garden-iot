"""Builds the "Garden automation" rule chain (T12) as ThingsBoard rule-chain JSON.

    python coreiot/rule_chain.py      # regenerates coreiot/rule_chains/garden_automation.json

The chain replaces the root chain for the garden-controller and garden-tank
profiles, so it keeps the root chain's duties (alarm rules, saving telemetry
and attributes, delivering dashboard RPCs) and adds the automation branches.
Scripts are TBEL; metadata values arrive as strings, so they are parsed.
"""

from __future__ import annotations

import json
from pathlib import Path
from typing import Any

NAME = "Garden automation"
OUT = Path(__file__).resolve().parent / "rule_chains" / "garden_automation.json"
PKG = "org.thingsboard.rule.engine"
RPC_TYPE = "RPC_CALL_FROM_SERVER_TO_DEVICE"
# The editor refuses negative positions ("Coordinates not valid." and an empty canvas),
# so the layout below, drawn around y = 0, is moved down by this much.
LAYOUT_TOP = 120

# Local hour in Asia/Ho_Chi_Minh (UTC+7, no DST) from the message timestamp.
HOUR = "var h = (Math.floor(parseDouble(metadata.ts) / 3600000) + 7) % 24;"
SHARED = ("soil_dry", "fan_on_c", "fan_full_c", "light_low", "light_from_h", "light_to_h", "tank_block")

WATER_FILTER = """var dry = metadata.shared_soil_dry != null ? parseInt(metadata.shared_soil_dry) : 35;
return msg.mode == "auto" && msg.soil != null && msg.soil < dry
    && msg.pump_ready == true && msg.pump == false;"""

# Two fan steps: 50 % above fan_on_c, 100 % above fan_full_c.
FAN_DESIRED = """var half = metadata.shared_fan_on_c != null ? parseFloat(metadata.shared_fan_on_c) : 33.0;
var full = metadata.shared_fan_full_c != null ? parseFloat(metadata.shared_fan_full_c) : 35.0;
var desired = msg.temperature > full ? 100 : (msg.temperature > half ? 50 : 0);"""
FAN_FILTER = f"""if (msg.mode != "auto" || msg.temperature == null || msg.fan == null) {{ return false; }}
{FAN_DESIRED}
return desired != msg.fan;"""

# Grow-light hours [from, to) in local time; from > to wraps past midnight, 0-24 means all day.
LIGHT_DESIRED = f"""var low = metadata.shared_light_low != null ? parseInt(metadata.shared_light_low) : 30;
var fromH = metadata.shared_light_from_h != null ? parseInt(metadata.shared_light_from_h) : 6;
var toH = metadata.shared_light_to_h != null ? parseInt(metadata.shared_light_to_h) : 18;
{HOUR}
var inHours = fromH <= toH ? (h >= fromH && h < toH) : (h >= fromH || h < toH);
var desired = msg.light < low && inHours;"""
LIGHT_FILTER = f"""if (msg.mode != "auto" || msg.light == null || msg.grow_light == null) {{ return false; }}
{LIGHT_DESIRED}
return desired != msg.grow_light;"""

NIGHT_FILTER = f"""if (msg.motion != true) {{ return false; }}
{HOUR}
return h >= 22 || h < 5;"""


def _rpc(method: str, params_expr: str, prelude: str = "") -> str:
    return (
        f"{prelude}\nreturn {{msg: {{method: \"{method}\", params: {params_expr}}}, "
        f"metadata: metadata, msgType: \"{RPC_TYPE}\"}};"
    ).strip()


def _script(code: str) -> dict[str, str]:
    return {"scriptLang": "TBEL", "jsScript": code, "tbelScript": code}


def _node(clazz: str, name: str, config: dict[str, Any], x: int, y: int, version: int = 0) -> dict[str, Any]:
    return {
        "type": f"{PKG}.{clazz}",
        "name": name,
        "singletonMode": False,
        "configurationVersion": version,
        "configuration": config,
        "additionalInfo": {"layoutX": x, "layoutY": y + LAYOUT_TOP},
    }


def _create_alarm(alarm_type: str, severity: str, x: int, y: int) -> dict[str, Any]:
    config = {
        "alarmType": alarm_type,
        "severity": severity,
        "propagate": False,
        "propagateToOwner": False,
        "propagateToTenant": False,
        "useMessageAlarmData": False,
        "overwriteAlarmDetails": False,
        "dynamicSeverity": False,
        "relationTypes": [],
        "scriptLang": "TBEL",
        "alarmDetailsBuildJs": "return {};",
        "alarmDetailsBuildTbel": "return {};",
    }
    return _node("action.TbCreateAlarmNode", f"Create alarm: {alarm_type}", config, x, y)


def build() -> dict[str, Any]:
    log_script = "return 'Automation: ' + JSON.stringify(msg);"
    nodes = [
        # 0..8: the root chain's duties
        _node("profile.TbDeviceProfileNode", "Device profile (alarm rules)",
              {"persistAlarmRulesState": False, "fetchAlarmRulesStateOnStart": False}, 60, 160, 1),
        _node("filter.TbMsgTypeSwitchNode", "Message type switch", {"version": 0}, 340, 160),
        _node("telemetry.TbMsgTimeseriesNode", "Save timeseries",
              {"defaultTTL": 0, "useServerTs": False, "processingSettings": {"type": "ON_EVERY_MESSAGE"}}, 640, 40, 1),
        _node("telemetry.TbMsgAttributesNode", "Save client attributes",
              {"processingSettings": {"type": "ON_EVERY_MESSAGE"}, "scope": "CLIENT_SCOPE", "notifyDevice": False,
               "sendAttributesUpdatedNotification": False, "updateAttributesOnlyOnValueChange": True}, 640, 120, 3),
        _node("action.TbLogNode", "Log RPC from device", _script("return JSON.stringify(msg);"), 640, 200),
        _node("rpc.TbSendRPCRequestNode", "Deliver dashboard RPC", {"timeoutInSeconds": 60}, 640, 280),
        _create_alarm("Node offline", "CRITICAL", 640, 360),
        _node("action.TbClearAlarmNode", "Clear alarm: Node offline",
              {"alarmType": "Node offline", "scriptLang": "TBEL",
               "alarmDetailsBuildJs": "return {};", "alarmDetailsBuildTbel": "return {};"}, 640, 440),
        _node("action.TbLogNode", "Log other", _script("return msgType;"), 640, 520),
        # 9: enrichment with Node A's shared thresholds (absent for Node B: still Success)
        _node("metadata.TbGetAttributesNode", "Thresholds (shared attributes)",
              {"fetchTo": "METADATA", "clientAttributeNames": [], "sharedAttributeNames": list(SHARED),
               "serverAttributeNames": [], "latestTsKeyNames": [], "tellFailureIfAbsent": False,
               "getLatestValueWithTs": False}, 940, 40, 1),
        # 10..13: decisions
        _node("filter.TbJsFilterNode", "Soil dry in AUTO?", _script(WATER_FILTER), 1240, -80),
        _node("filter.TbJsFilterNode", "Fan state wrong?", _script(FAN_FILTER), 1240, 20),
        _node("filter.TbJsFilterNode", "Grow light state wrong?", _script(LIGHT_FILTER), 1240, 120),
        _node("filter.TbJsFilterNode", "Motion at night?", _script(NIGHT_FILTER), 1240, 220),
        # 14..17: commands
        _node("transform.TbTransformMsgNode", "setPump 15 s", _script(_rpc("setPump", "{on: true, duration: 15, auto: true}")),
              1540, -80),
        _node("transform.TbTransformMsgNode", "setFan", _script(_rpc("setFan", "{level: desired}", FAN_DESIRED)),
              1540, 20),
        _node("transform.TbTransformMsgNode", "setGrowLight",
              _script(_rpc("setGrowLight", "{on: desired}", LIGHT_DESIRED)), 1540, 120),
        _node("transform.TbTransformMsgNode", "buzz 2 s", _script(_rpc("buzz", "{ms: 2000}")), 1540, 220),
        # 18..20: outputs
        _node("rpc.TbSendRPCRequestNode", "Send automation RPC", {"timeoutInSeconds": 30}, 1840, 60),
        _node("action.TbLogNode", "Log decision", _script(log_script), 1840, 160),
        _create_alarm("Night motion", "WARNING", 1540, 320),
    ]
    links = [
        (0, 1, "Success"),
        (1, 2, "Post telemetry"),
        (1, 3, "Post attributes"),
        (1, 4, "RPC Request from Device"),
        (1, 5, "RPC Request to Device"),
        (1, 6, "Inactivity Event"),
        (1, 7, "Activity Event"),
        (1, 8, "Other"),
        (2, 9, "Success"),
        (9, 10, "Success"),
        (9, 11, "Success"),
        (9, 12, "Success"),
        (9, 13, "Success"),
        (10, 14, "True"),
        (11, 15, "True"),
        (12, 16, "True"),
        (13, 17, "True"),
        (13, 20, "True"),
        (14, 18, "Success"),
        (15, 18, "Success"),
        (16, 18, "Success"),
        (17, 18, "Success"),
        (14, 19, "Success"),
        (15, 19, "Success"),
        (16, 19, "Success"),
        (17, 19, "Success"),
    ]
    return {
        "ruleChain": {"name": NAME, "type": "CORE", "root": False, "debugMode": False,
                      "additionalInfo": {"description": "Smart garden: alarms, automation in AUTO mode, night motion"}},
        "metadata": {
            "firstNodeIndex": 0,
            "nodes": nodes,
            "connections": [{"fromIndex": a, "toIndex": b, "type": t} for a, b, t in links],
            "ruleChainConnections": [],
        },
    }


if __name__ == "__main__":
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps(build(), indent=2) + "\n", encoding="utf-8")
    print(f"wrote {OUT}")
