"""Device-profile alarm rules (T13) in ThingsBoard's DeviceProfileAlarm JSON format."""

from __future__ import annotations

import re
from typing import Any

OPERATIONS = {
    ">": "GREATER",
    "<": "LESS",
    ">=": "GREATER_OR_EQUAL",
    "<=": "LESS_OR_EQUAL",
    "==": "EQUAL",
    "!=": "NOT_EQUAL",
}


def _condition(key: str, op: str, value: Any) -> dict[str, Any]:
    kind = "BOOLEAN" if isinstance(value, bool) else "NUMERIC"
    return {
        "condition": [
            {
                "key": {"type": "TIME_SERIES", "key": key},
                "valueType": kind,
                "value": None,
                "predicate": {
                    "type": kind,
                    "operation": OPERATIONS[op],
                    "value": {"defaultValue": value, "userValue": None, "dynamicValue": None},
                },
            }
        ],
        "spec": {"type": "SIMPLE"},
    }


def _rule(key: str, op: str, value: Any, schedule: dict | None = None) -> dict[str, Any]:
    return {"condition": _condition(key, op, value), "schedule": schedule, "alarmDetails": None, "dashboardId": None}


def alarm_rule(
    alarm_type: str,
    key: str,
    op: str,
    value: float,
    clear_op: str,
    clear_value: float,
    severity: str = "MAJOR",
    schedule: dict | None = None,
) -> dict[str, Any]:
    return {
        "id": re.sub(r"[^a-z0-9]+", "_", alarm_type.lower()).strip("_"),
        "alarmType": alarm_type,
        "createRules": {severity: _rule(key, op, value, schedule)},
        "clearRule": _rule(key, clear_op, clear_value),
        "propagate": False,
        "propagateToOwner": False,
        "propagateToTenant": False,
        "propagateRelationTypes": None,
    }


def controller_profile_data() -> dict[str, Any]:
    return {"alarms": [alarm_rule("High temperature", "temperature", ">", 35, "<", 33, severity="MAJOR")]}


def tank_profile_data() -> dict[str, Any]:
    return {
        "alarms": [
            alarm_rule("Tank low", "tank_pct", "<", 15, ">=", 20, severity="CRITICAL"),
            # Node B's flame sensor and MQ-135 (added 01/12). air_ratio = MQ-135
            # output / clean-air baseline: room air ~1.0-1.2, breath ~2 on the bench.
            alarm_rule("Fire detected", "flame", "==", True, "==", False, severity="CRITICAL"),
            alarm_rule("Poor air", "air_ratio", ">", 1.5, "<", 1.3, severity="WARNING"),
        ]
    }
