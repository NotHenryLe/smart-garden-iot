import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import profiles  # noqa: E402


def condition(rule: dict) -> dict:
    return rule["condition"]["condition"][0]


def test_alarm_rule_shape():
    rule = profiles.alarm_rule("High temperature", "temperature", ">", 35, "<", 33, severity="MAJOR")
    assert rule["alarmType"] == "High temperature"
    assert rule["id"] == "high_temperature"
    create = rule["createRules"]["MAJOR"]
    c = condition(create)
    assert c["key"] == {"type": "TIME_SERIES", "key": "temperature"}
    assert c["valueType"] == "NUMERIC"
    assert c["predicate"]["type"] == "NUMERIC"
    assert c["predicate"]["operation"] == "GREATER"
    assert c["predicate"]["value"]["defaultValue"] == 35
    assert create["condition"]["spec"] == {"type": "SIMPLE"}
    assert create["schedule"] is None
    clear = condition(rule["clearRule"])
    assert clear["predicate"]["operation"] == "LESS"
    assert clear["predicate"]["value"]["defaultValue"] == 33
    assert rule["propagate"] is False


def tank_alarm(alarm_type: str) -> dict:
    (rule,) = [a for a in profiles.tank_profile_data()["alarms"] if a["alarmType"] == alarm_type]
    return rule


def test_tank_low_rule_values():
    rule = tank_alarm("Tank low")
    assert list(rule["createRules"]) == ["CRITICAL"]
    assert condition(rule["createRules"]["CRITICAL"])["predicate"]["value"]["defaultValue"] == 15
    assert condition(rule["createRules"]["CRITICAL"])["predicate"]["operation"] == "LESS"
    assert condition(rule["clearRule"])["predicate"]["operation"] == "GREATER_OR_EQUAL"
    assert condition(rule["clearRule"])["predicate"]["value"]["defaultValue"] == 20


def test_profile_alarm_types():
    assert [a["alarmType"] for a in profiles.controller_profile_data()["alarms"]] == ["High temperature"]
    # Fire detected / Poor air: Node B's flame sensor and MQ-135, added 01/12.
    assert [a["alarmType"] for a in profiles.tank_profile_data()["alarms"]] == [
        "Tank low",
        "Fire detected",
        "Poor air",
    ]


def test_fire_detected_rule_values():
    rule = tank_alarm("Fire detected")
    assert rule["id"] == "fire_detected"
    assert list(rule["createRules"]) == ["CRITICAL"]
    create = condition(rule["createRules"]["CRITICAL"])
    assert create["key"] == {"type": "TIME_SERIES", "key": "flame"}
    assert create["valueType"] == "BOOLEAN"
    assert create["predicate"]["operation"] == "EQUAL"
    assert create["predicate"]["value"]["defaultValue"] is True
    assert condition(rule["clearRule"])["predicate"]["value"]["defaultValue"] is False


def test_poor_air_rule_values():
    rule = tank_alarm("Poor air")
    assert list(rule["createRules"]) == ["WARNING"]
    create = condition(rule["createRules"]["WARNING"])
    assert create["key"] == {"type": "TIME_SERIES", "key": "air_ratio"}
    assert create["predicate"]["operation"] == "GREATER"
    assert create["predicate"]["value"]["defaultValue"] == 1.5
    clear = condition(rule["clearRule"])
    assert clear["predicate"]["operation"] == "LESS"
    assert clear["predicate"]["value"]["defaultValue"] == 1.3


def test_boolean_rule():
    rule = profiles.alarm_rule("Door", "open", "==", True, "==", False)
    c = condition(rule["createRules"]["MAJOR"])
    assert c["valueType"] == "BOOLEAN"
    assert c["predicate"] == {"type": "BOOLEAN", "operation": "EQUAL", "value": {"defaultValue": True, "userValue": None, "dynamicValue": None}}
