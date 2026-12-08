import dataclasses
import hashlib
import json
import zlib

import httpx
import pytest
import respx

from smart_gateway import ota as ota_mod
from smart_gateway.ota import OtaError, OtaManager, default_fetch, local_ip_for, verify_checksum
from smart_gateway.router import Router
from smart_gateway.web import FW_NAME

from .conftest import make_config

A = "SG-NodeA-Controller"
B = "SG-NodeB-Tank"
FW = b"\xe9" + bytes(range(256)) * 40  # stands in for a firmware image
FW_MD5 = hashlib.md5(FW).hexdigest()


def fw_attrs(version="1.2.0", data=FW, algo="SHA256", checksum=None, title="garden-node-a"):
    return {
        "fw_title": title,
        "fw_version": version,
        "fw_size": len(data),
        "fw_checksum_algorithm": algo,
        "fw_checksum": checksum if checksum is not None else hashlib.sha256(data).hexdigest(),
    }


class FakeFetch:
    def __init__(self, data: bytes = FW) -> None:
        self.data = data
        self.urls: list[str] = []
        self.error: Exception | None = None

    def __call__(self, url: str) -> bytes:
        self.urls.append(url)
        if self.error:
            raise self.error
        return self.data


@pytest.fixture
def fetch():
    return FakeFetch()


@pytest.fixture
def cfg(tmp_path):
    c = make_config(tmp_path)
    c.fw_dir.mkdir()
    return c


def make(cfg, local, cloud, buffer, events, clock, fetch, run=lambda job: job()):
    router = Router(cfg, local, cloud, buffer, events, clock)
    router.on_cloud_connected()
    manager = OtaManager(router, cfg, fetch=fetch, clock=clock, run=run)
    cloud.clear()
    return router, manager


@pytest.fixture
def gw(cfg, local, cloud, buffer, events, clock, fetch):
    return make(cfg, local, cloud, buffer, events, clock, fetch)


def status(router, fw="1.1.0", title="garden-node-a", ip="192.168.1.23", node="node-a"):
    body = {"online": True, "fw": fw, "fw_title": title, "ip": ip}
    router.on_local_message(f"garden/{node}/status", json.dumps(body).encode())


def assign(router, device=A, **kw):
    """CoreIOT pushes the shared fw_* attributes when a package is assigned."""
    router.on_cloud_message("v1/gateway/attributes", json.dumps({"device": device, "data": fw_attrs(**kw)}).encode())


def node_fw_state(router, body):
    router.on_local_message("garden/node-a/fw_state", json.dumps(body).encode())


def reports(cloud, device=A):
    """fw_state telemetry points sent to the cloud for `device`, oldest first."""
    out = []
    for batch in cloud.all("v1/gateway/telemetry"):
        for point in batch.get(device, []):
            if "fw_state" in point["values"]:
                out.append(point["values"])
    return out


def states(cloud):
    return [r["fw_state"] for r in reports(cloud)]


def ota_orders(local):
    return local.all("garden/node-a/ota")


# --- the normal path ------------------------------------------------------------


def test_full_update(gw, cloud, local, fetch, cfg, events):
    router, _ = gw
    status(router)
    assign(router)
    assert fetch.urls == ["http://localhost:9090/api/v1/node-a-token/firmware?title=garden-node-a&version=1.2.0"]
    assert (cfg.fw_dir / "garden-node-a-1.2.0.bin").read_bytes() == FW
    assert states(cloud) == ["DOWNLOADING", "DOWNLOADED", "VERIFIED"]
    assert ota_orders(local) == [
        {"url": "http://192.168.1.10:8080/fw/garden-node-a-1.2.0.bin", "version": "1.2.0", "md5": FW_MD5}
    ]
    node_fw_state(router, {"fw_state": "UPDATING"})
    assert states(cloud)[-1] == "UPDATING"
    status(router, fw="1.2.0")
    assert states(cloud) == ["DOWNLOADING", "DOWNLOADED", "VERIFIED", "UPDATING", "UPDATED"]
    assert "ota" in [e.kind for e in events.recent(50)]


def test_download_runs_outside_the_message_handler(cfg, local, cloud, buffer, events, clock, fetch):
    jobs = []
    router, _ = make(cfg, local, cloud, buffer, events, clock, fetch, run=jobs.append)
    status(router)
    assign(router)
    assert states(cloud) == ["DOWNLOADING"]
    assert fetch.urls == []
    jobs.pop()()
    assert states(cloud) == ["DOWNLOADING", "DOWNLOADED", "VERIFIED"]
    assert len(ota_orders(local)) == 1


def test_newer_assignment_wins_over_running_download(cfg, local, cloud, buffer, events, clock, fetch):
    jobs = []
    router, _ = make(cfg, local, cloud, buffer, events, clock, fetch, run=jobs.append)
    status(router)
    assign(router, version="1.2.0")
    assign(router, version="1.3.0")
    first, second = jobs
    first()
    assert ota_orders(local) == []
    second()
    assert [o["version"] for o in ota_orders(local)] == ["1.3.0"]


def test_page_shows_ota_state(gw):
    router, _ = gw
    status(router)
    assign(router)
    assert router.snapshot()["nodes"]["node-a"]["telemetry"]["fw_state"] == "VERIFIED"


def test_waits_for_node_a_before_ordering(gw, cloud, local):
    router, _ = gw
    assign(router)
    assert states(cloud) == ["DOWNLOADING", "DOWNLOADED", "VERIFIED"]
    assert ota_orders(local) == []
    status(router)
    assert len(ota_orders(local)) == 1


def test_order_sent_again_when_node_a_reconnects_before_starting(gw, local):
    router, _ = gw
    status(router)
    assign(router)
    router.on_local_message("garden/node-a/status", b'{"online":false}')
    status(router)  # back on the old version without having said UPDATING
    assert len(ota_orders(local)) == 2


def test_gives_up_after_three_orders(gw, cloud, local):
    router, _ = gw
    status(router)
    assign(router)
    status(router)
    status(router)
    assert len(ota_orders(local)) == 3
    status(router)
    assert len(ota_orders(local)) == 3
    assert states(cloud)[-1] == "FAILED"
    assert "3 orders" in last_error(cloud)


def test_attribute_response_on_connect_starts_update(gw, cloud, fetch):
    router, _ = gw
    status(router)
    router.on_cloud_connected()
    req = cloud.last("v1/gateway/attributes/request")
    body = {"id": req["id"], "device": A, "values": fw_attrs()}
    router.on_cloud_message("v1/gateway/attributes/response", json.dumps(body).encode())
    assert len(fetch.urls) == 1
    assert states(cloud)[-1] == "VERIFIED"


def test_public_host_auto_detected(cfg, local, cloud, buffer, events, clock, fetch, monkeypatch):
    seen = []
    monkeypatch.setattr(ota_mod, "local_ip_for", lambda ip: seen.append(ip) or "10.0.0.5")
    router, _ = make(dataclasses.replace(cfg, public_host=None), local, cloud, buffer, events, clock, fetch)
    status(router, ip="10.0.0.23")
    assign(router)
    assert seen == ["10.0.0.23"]
    assert ota_orders(local)[0]["url"] == "http://10.0.0.5:8080/fw/garden-node-a-1.2.0.bin"


def test_file_name_is_safe(gw, cfg, local):
    router, _ = gw
    status(router)
    assign(router, version="1.2.0 beta/x")
    name = ota_orders(local)[0]["url"].rsplit("/", 1)[1]
    assert name == "garden-node-a-1.2.0_beta_x.bin"
    assert FW_NAME.match(name)
    assert (cfg.fw_dir / name).is_file()


# --- nothing to do ----------------------------------------------------------------


def test_already_on_target_reports_updated(gw, cloud, fetch, local):
    router, _ = gw
    status(router, fw="1.2.0")
    assign(router, version="1.2.0")
    assert fetch.urls == []
    assert states(cloud) == ["UPDATED"]
    assert ota_orders(local) == []


def test_same_assignment_twice_downloads_once(gw, fetch):
    router, _ = gw
    status(router)
    assign(router)
    assign(router)
    assert len(fetch.urls) == 1


def test_ignores_other_devices_and_nodes(gw, cloud, fetch, local):
    router, _ = gw
    status(router)
    assign(router, device=B)
    status(router, node="node-b")
    router.on_local_message("garden/node-b/fw_state", b'{"fw_state":"FAILED"}')
    assert fetch.urls == []
    assert reports(cloud) == [] and reports(cloud, B) == []
    assert ota_orders(local) == []


def test_partial_attributes_wait_for_title_and_version(gw, fetch):
    router, _ = gw
    router.on_cloud_message("v1/gateway/attributes", json.dumps({"device": A, "data": {"fw_size": 10}}).encode())
    assert fetch.urls == []


# --- failures ----------------------------------------------------------------------


def last_error(cloud):
    failed = [r for r in reports(cloud) if r["fw_state"] == "FAILED"]
    assert failed, f"no FAILED report in {states(cloud)}"
    return failed[-1].get("fw_error", "")


def test_checksum_mismatch(gw, cloud, local, cfg):
    router, _ = gw
    status(router)
    assign(router, checksum="00" * 32)
    assert states(cloud) == ["DOWNLOADING", "DOWNLOADED", "FAILED"]
    assert "checksum" in last_error(cloud)
    assert ota_orders(local) == []
    assert list(cfg.fw_dir.iterdir()) == []


def test_size_mismatch(gw, cloud, fetch):
    router, _ = gw
    fetch.data = FW[:-1]
    status(router)
    assign(router)
    assert states(cloud) == ["DOWNLOADING", "FAILED"]
    assert "size" in last_error(cloud)


def test_unsupported_checksum_algorithm(gw, cloud):
    router, _ = gw
    status(router)
    assign(router, algo="MURMUR3_128", checksum="ab" * 16)
    assert "MURMUR3_128" in last_error(cloud)


def test_title_mismatch(gw, cloud, fetch):
    router, _ = gw
    status(router)
    assign(router, title="other-board")
    assert fetch.urls == []
    assert states(cloud) == ["FAILED"]
    assert "other-board" in last_error(cloud)


def test_download_error_does_not_leak_the_token(gw, cloud, fetch, events):
    router, _ = gw
    fetch.error = RuntimeError("GET http://localhost:9090/api/v1/node-a-token/firmware failed")
    status(router)
    assign(router)
    error = last_error(cloud)
    assert "node-a-token" not in error
    assert "RuntimeError" in error
    assert all("node-a-token" not in e.message for e in events.recent(50))


def test_download_http_error_reported(gw, cloud, fetch):
    router, _ = gw
    fetch.error = OtaError("HTTP 404")
    status(router)
    assign(router)
    assert last_error(cloud) == "download failed: HTTP 404"


def test_missing_node_a_token(cfg, local, cloud, buffer, events, clock, fetch):
    no_token = dataclasses.replace(cfg, cloud=dataclasses.replace(cfg.cloud, node_a_token=None))
    router, _ = make(no_token, local, cloud, buffer, events, clock, fetch)
    status(router)
    assign(router)
    assert fetch.urls == []
    assert "token" in last_error(cloud)


def test_node_reports_failure(gw, cloud):
    router, _ = gw
    status(router)
    assign(router)
    node_fw_state(router, {"fw_state": "UPDATING"})
    node_fw_state(router, {"fw_state": "FAILED", "fw_error": "Wrong MD5"})
    assert reports(cloud)[-1] == {"fw_state": "FAILED", "fw_error": "Wrong MD5"}


def test_node_back_on_old_version_after_updating_fails(gw, cloud, local):
    router, _ = gw
    status(router)
    assign(router)
    node_fw_state(router, {"fw_state": "UPDATING"})
    status(router, fw="1.1.0")
    assert states(cloud)[-1] == "FAILED"
    assert "1.1.0" in last_error(cloud)
    assert len(ota_orders(local)) == 1  # no retry loop


def test_timeout_without_answer(gw, cloud, clock):
    router, manager = gw
    status(router)
    assign(router)
    clock.advance(179)
    manager.tick()
    assert states(cloud)[-1] == "VERIFIED"
    clock.advance(2)
    manager.tick()
    assert states(cloud)[-1] == "FAILED"
    assert "timeout" in last_error(cloud)
    manager.tick()
    assert states(cloud).count("FAILED") == 1


def test_unknown_node_state_ignored(gw, cloud):
    router, _ = gw
    status(router)
    assign(router)
    node_fw_state(router, {"fw_state": "EXPLODED"})
    node_fw_state(router, {"fw_state": 3})
    assert states(cloud) == ["DOWNLOADING", "DOWNLOADED", "VERIFIED"]


def test_new_assignment_after_failure_retries(gw, cloud, fetch, local):
    router, _ = gw
    status(router)
    assign(router, checksum="00" * 32)
    assign(router)
    assert len(fetch.urls) == 2
    assert states(cloud)[-1] == "VERIFIED"
    assert len(ota_orders(local)) == 1


# --- helpers ---------------------------------------------------------------------------


@pytest.mark.parametrize(
    ("algo", "checksum"),
    [
        ("MD5", hashlib.md5(FW).hexdigest()),
        ("SHA256", hashlib.sha256(FW).hexdigest().upper()),
        ("SHA384", hashlib.sha384(FW).hexdigest()),
        ("SHA512", hashlib.sha512(FW).hexdigest()),
        ("CRC32", f"{zlib.crc32(FW):08x}"),
        ("CRC32", zlib.crc32(FW).to_bytes(4, "little").hex()),  # Guava's byte order, used by ThingsBoard
    ],
)
def test_verify_checksum_accepts(algo, checksum):
    verify_checksum(FW, algo, checksum)


def test_verify_checksum_rejects():
    with pytest.raises(OtaError, match="checksum"):
        verify_checksum(FW, "SHA256", hashlib.sha256(b"other").hexdigest())
    with pytest.raises(OtaError, match="unsupported"):
        verify_checksum(FW, "MURMUR3_32", "00")


@respx.mock
def test_default_fetch():
    url = "http://tb.test/api/v1/secret-token/firmware?title=t&version=1"
    respx.get(url).mock(return_value=httpx.Response(200, content=FW))
    assert default_fetch(url) == FW


@respx.mock
def test_default_fetch_error_hides_the_url():
    url = "http://tb.test/api/v1/secret-token/firmware?title=t&version=1"
    respx.get(url).mock(return_value=httpx.Response(404))
    with pytest.raises(OtaError) as info:
        default_fetch(url)
    assert str(info.value) == "HTTP 404"
    respx.get(url).mock(side_effect=httpx.ConnectError("boom secret-token"))
    with pytest.raises(OtaError) as info:
        default_fetch(url)
    assert "secret-token" not in str(info.value)


def test_local_ip_for_loopback():
    assert local_ip_for("127.0.0.1") == "127.0.0.1"
