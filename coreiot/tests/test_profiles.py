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


def test_tank_low_rule_values():
    (rule,) = profiles.tank_profile_data()["alarms"]
    assert rule["alarmType"] == "Tank low"
    assert list(rule["createRules"]) == ["CRITICAL"]
    assert condition(rule["createRules"]["CRITICAL"])["predicate"]["value"]["defaultValue"] == 15
    assert condition(rule["createRules"]["CRITICAL"])["predicate"]["operation"] == "LESS"
    assert condition(rule["clearRule"])["predicate"]["operation"] == "GREATER_OR_EQUAL"
    assert condition(rule["clearRule"])["predicate"]["value"]["defaultValue"] == 20


def test_profiles_have_one_alarm_each():
    assert [a["alarmType"] for a in profiles.controller_profile_data()["alarms"]] == ["High temperature"]
    assert [a["alarmType"] for a in profiles.tank_profile_data()["alarms"]] == ["Tank low"]


def test_boolean_rule():
    rule = profiles.alarm_rule("Door", "open", "==", True, "==", False)
    c = condition(rule["createRules"]["MAJOR"])
    assert c["valueType"] == "BOOLEAN"
    assert c["predicate"] == {"type": "BOOLEAN", "operation": "EQUAL", "value": {"defaultValue": True, "userValue": None, "dynamicValue": None}}
