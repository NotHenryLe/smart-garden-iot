from __future__ import annotations

import json
from pathlib import Path

import pytest

from smart_gateway.config import CloudTarget, GatewayConfig, NodeSpec
from smart_gateway.store import EventLog, TelemetryBuffer


class FakeClock:
    def __init__(self, t: float = 1_764_400_000.0) -> None:
        self.t = t

    def __call__(self) -> float:
        return self.t

    def advance(self, seconds: float) -> None:
        self.t += seconds


class FakePublisher:
    """Records publishes; set ok=False to simulate a failed publish."""

    def __init__(self) -> None:
        self.messages: list[tuple[str, bytes, bool]] = []
        self.ok = True

    def publish(self, topic: str, payload: bytes, qos: int = 1, retain: bool = False) -> bool:
        if self.ok:
            self.messages.append((topic, payload, retain))
        return self.ok

    def all(self, topic: str) -> list[dict]:
        return [json.loads(p) for t, p, _ in self.messages if t == topic]

    def last(self, topic: str) -> dict:
        found = self.all(topic)
        assert found, f"nothing published on {topic}; got {[t for t, _, _ in self.messages]}"
        return found[-1]

    def last_retain(self, topic: str) -> bool:
        return [r for t, _, r in self.messages if t == topic][-1]

    def clear(self) -> None:
        self.messages.clear()


def make_config(tmp: Path | None = None) -> GatewayConfig:
    return GatewayConfig(
        cloud=CloudTarget("local", "localhost", 1884, "http://localhost:9090", "gw-token", "node-a-token"),
        local_host="localhost",
        local_port=1885,
        http_port=8080,
        public_host="192.168.1.10",
        nodes={
            "node-a": NodeSpec("SG-NodeA-Controller", "garden-controller"),
            "node-b": NodeSpec("SG-NodeB-Tank", "garden-tank"),
        },
        buffer_path=Path(":memory:"),
        fw_dir=(tmp or Path(".")) / "fw",
    )


@pytest.fixture
def clock() -> FakeClock:
    return FakeClock()


@pytest.fixture
def local() -> FakePublisher:
    return FakePublisher()


@pytest.fixture
def cloud() -> FakePublisher:
    return FakePublisher()


@pytest.fixture
def buffer() -> TelemetryBuffer:
    return TelemetryBuffer(":memory:")


@pytest.fixture
def events() -> EventLog:
    return EventLog(":memory:")
