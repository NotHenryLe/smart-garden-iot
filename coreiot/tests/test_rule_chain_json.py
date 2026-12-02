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
