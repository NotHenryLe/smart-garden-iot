"""The committed rule chain JSON matches its builder and keeps the rules the firmware relies on."""

import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import rule_chain  # noqa: E402


def node(chain, name):
    return next(n for n in chain["metadata"]["nodes"] if n["name"] == name)


def test_committed_json_matches_builder():
    committed = json.loads(rule_chain.OUT.read_text(encoding="utf-8"))
    assert committed == rule_chain.build()


def test_watering_rpc_is_marked_automatic():
    script = node(rule_chain.build(), "setPump 15 s")["configuration"]["tbelScript"]
    assert "auto: true" in script
    assert "duration: 15" in script


def test_dashboard_rpcs_still_delivered():
    chain = rule_chain.build()
    names = [n["name"] for n in chain["metadata"]["nodes"]]
    switch = names.index("Message type switch")
    deliver = names.index("Deliver dashboard RPC")
    assert {"fromIndex": switch, "toIndex": deliver, "type": "RPC Request to Device"} in chain["metadata"]["connections"]


def test_thresholds_fetched_for_fan_steps_and_light_hours():
    names = node(rule_chain.build(), "Thresholds (shared attributes)")["configuration"]["sharedAttributeNames"]
    assert {"fan_on_c", "fan_full_c", "light_low", "light_from_h", "light_to_h"} <= set(names)


def test_fan_has_two_steps_and_light_uses_configured_hours():
    fan = node(rule_chain.build(), "setFan")["configuration"]["tbelScript"]
    assert "shared_fan_full_c" in fan and "? 100" in fan and "? 50" in fan
    light = node(rule_chain.build(), "setGrowLight")["configuration"]["tbelScript"]
    assert "shared_light_from_h" in light and "shared_light_to_h" in light
    assert "h >= 6 && h < 18" not in light


def test_layout_coordinates_not_negative():
    # The rule-chain editor refuses negative positions ("Coordinates not valid.") and shows an empty canvas.
    for n in rule_chain.build()["metadata"]["nodes"]:
        info = n["additionalInfo"]
        assert info["layoutX"] >= 0 and info["layoutY"] >= 0, n["name"]
