import hashlib

import pytest
from fastapi.testclient import TestClient

from smart_gateway.store import EventLog
from smart_gateway.web import create_app


class StubRouter:
    def __init__(self):
        self.sent = []
        self.listeners = []

    def snapshot(self):
        return {"cloud_connected": True, "target": "local", "nodes": {}, "stats": {}, "pending_rpcs": 0}

    def send_local_command(self, node, method, params):
        if node not in ("node-a", "node-b"):
            raise KeyError(node)
        self.sent.append((node, method, params))
        return 7

    def add_listener(self, fn):
        self.listeners.append(fn)


@pytest.fixture
def router():
    return StubRouter()


@pytest.fixture
def events():
    return EventLog(":memory:")


@pytest.fixture
def client(router, events, tmp_path):
    (tmp_path / "garden-node-a-1.1.0.bin").write_bytes(b"\x01firmware")
    (tmp_path / "config.yaml").write_text("secret: 1")
    return TestClient(create_app(router, events, tmp_path))


def test_index_served(client):
    r = client.get("/")
    assert r.status_code == 200
    assert "text/html" in r.headers["content-type"]
    assert "Smart Garden" in r.text


def test_state_returns_snapshot(client, router):
    r = client.get("/api/state")
    assert r.status_code == 200
    assert r.json() == router.snapshot()


def test_cmd_calls_router(client, router):
    r = client.post("/api/cmd", json={"node": "node-a", "method": "setFan", "params": {"level": 60}})
    assert r.status_code == 200
    assert r.json() == {"id": 7}
    assert router.sent == [("node-a", "setFan", {"level": 60})]


def test_cmd_unknown_node_404(client):
    r = client.post("/api/cmd", json={"node": "node-z", "method": "getState", "params": {}})
    assert r.status_code == 404


def test_events_limit(client, events):
    for i in range(5):
        events.add("online", "dev", f"m{i}", i)
    r = client.get("/api/events", params={"limit": 2})
    assert r.status_code == 200
    assert [e["message"] for e in r.json()] == ["m4", "m3"]
    assert set(r.json()[0]) == {"ts_ms", "kind", "device", "message"}


def test_fw_served_with_md5_header(client):
    r = client.get("/fw/garden-node-a-1.1.0.bin")
    assert r.status_code == 200
    assert r.content == b"\x01firmware"
    assert r.headers["x-MD5"] == hashlib.md5(b"\x01firmware").hexdigest()


@pytest.mark.parametrize("path", ["/fw/..%2Fconfig.yaml", "/fw/config.yaml", "/fw/missing.bin"])
def test_fw_rejects_traversal(client, path):
    assert client.get(path).status_code == 404


def test_router_listener_registered(router, client):
    assert len(router.listeners) == 1
