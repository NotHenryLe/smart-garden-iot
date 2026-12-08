"""Firmware update over the air for Node A (T14), mediated by the gateway.

Assigning an OTA package to SG-NodeA-Controller on CoreIOT sets the shared attributes
fw_title, fw_version, fw_size, fw_checksum and fw_checksum_algorithm. The gateway then
  1. downloads the package from the device HTTP API with Node A's access token,
  2. checks its size and checksum and stores it in fw_dir (served on /fw/<file>),
  3. orders Node A to fetch it over the LAN (garden/node-a/ota, with its MD5),
  4. reports fw_state to CoreIOT: DOWNLOADING, DOWNLOADED, VERIFIED, UPDATING (said by
     Node A), then UPDATED once Node A's status after the reboot carries the new
     version, or FAILED with fw_error.
Node A never needs Internet access or a CoreIOT token.
"""

from __future__ import annotations

import hashlib
import logging
import re
import socket
import threading
import time
import zlib
from collections.abc import Callable
from dataclasses import dataclass
from typing import Any
from urllib.parse import quote

import httpx

from . import local_api
from .config import GatewayConfig
from .router import Router

log = logging.getLogger(__name__)

NODE = "node-a"
UPDATE_TIMEOUT_S = 180  # from the order to the reboot on the new version
MAX_ORDERS = 3          # orders sent again when Node A reconnects without starting
DOWNLOAD_TIMEOUT_S = 120
NODE_STATES = ("UPDATING", "FAILED")
HASHES = {"MD5": hashlib.md5, "SHA256": hashlib.sha256, "SHA384": hashlib.sha384, "SHA512": hashlib.sha512}
UNSAFE = re.compile(r"[^A-Za-z0-9._-]")


class OtaError(Exception):
    """An update step failed. The message is safe to publish: no URL, no token."""


def verify_checksum(data: bytes, algorithm: str, expected: str) -> None:
    algo = algorithm.upper()
    want = expected.strip().lower()
    if algo in HASHES:
        ok = HASHES[algo](data).hexdigest() == want
    elif algo == "CRC32":
        crc = zlib.crc32(data)
        # ThingsBoard prints CRC32 with Guava, which writes the bytes little-endian.
        ok = want in (f"{crc:08x}", crc.to_bytes(4, "little").hex())
    else:
        raise OtaError(f"unsupported checksum algorithm {algorithm or '(none)'}")
    if not ok:
        raise OtaError(f"{algo} checksum mismatch")


def default_fetch(url: str) -> bytes:
    try:
        resp = httpx.get(url, timeout=DOWNLOAD_TIMEOUT_S, follow_redirects=True)
    except httpx.HTTPError as exc:
        raise OtaError(type(exc).__name__) from None  # the exception text holds the URL
    if resp.status_code != 200:
        raise OtaError(f"HTTP {resp.status_code}")
    return resp.content


def local_ip_for(peer_ip: str) -> str:
    """Address of this PC on the interface that reaches `peer_ip` (no packet is sent)."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.connect((peer_ip, 9))
        return s.getsockname()[0]


@dataclass(frozen=True)
class Target:
    title: str
    version: str
    size: int | None
    checksum: str
    algorithm: str

    @property
    def key(self) -> tuple[str, str, str]:
        return self.title, self.version, self.checksum.lower()

    @property
    def file_name(self) -> str:
        return UNSAFE.sub("_", f"{self.title}-{self.version}") + ".bin"

    def __str__(self) -> str:
        return f"{self.title} {self.version}"


def _in_thread(job: Callable[[], None]) -> None:
    threading.Thread(target=job, name="ota-download", daemon=True).start()


class OtaManager:
    """Runs one update at a time for Node A. Installs itself as the router's OTA hooks."""

    def __init__(
        self,
        router: Router,
        cfg: GatewayConfig,
        fetch: Callable[[str], bytes] = default_fetch,
        clock: Callable[[], float] = time.time,
        run: Callable[[Callable[[], None]], None] = _in_thread,
        update_timeout_s: float = UPDATE_TIMEOUT_S,
    ) -> None:
        self._router = router
        self._cfg = cfg
        self._fetch = fetch
        self._clock = clock
        self._run = run
        self._timeout = update_timeout_s
        self._device = cfg.device_of(NODE)
        self._attrs: dict[str, Any] = {}
        self._target: Target | None = None
        # None, "downloading", "ready" (verified, waiting for Node A), "ordered",
        # "updating" (Node A said UPDATING), "done" or "failed".
        self._phase: str | None = None
        self._md5 = ""
        self._orders = 0
        self._since = 0.0
        self._node_fw: str | None = None
        self._node_title: str | None = None
        self._node_ip: str | None = None
        router.ota_hook = self.on_fw_attributes
        router.node_status_hook = self.on_node_status
        router.fw_state_hook = self.on_fw_state

    # --- reporting -------------------------------------------------------------------

    def _report(self, state: str, error: str | None = None) -> None:
        values: dict[str, Any] = {"fw_state": state}
        if error:
            values["fw_error"] = error
        self._router.report_device_telemetry(self._device, values)
        what = f" {self._target}" if self._target else ""
        self._router.log_event("ota", self._device, f"{state}{what}" + (f": {error}" if error else ""))
        log.info("OTA %s%s%s", state, what, f" ({error})" if error else "")

    def _fail(self, error: str) -> None:
        self._phase = "failed"
        self._report("FAILED", error)

    def _done(self) -> None:
        self._phase = "done"
        self._report("UPDATED")

    def _title_mismatch(self, target: Target) -> bool:
        if self._node_title and target.title != self._node_title:
            self._fail(f"package {target.title} does not match Node A firmware {self._node_title}")
            return True
        return False

    # --- events from the router (called with the router lock held) -------------------------

    def on_fw_attributes(self, device: str, attrs: dict[str, Any]) -> None:
        if device != self._device:
            return
        with self._router.lock:
            self._attrs.update(attrs)
            title, version = self._attrs.get("fw_title"), self._attrs.get("fw_version")
            if not (isinstance(title, str) and title and isinstance(version, str) and version):
                return
            size = self._attrs.get("fw_size")
            target = Target(
                title,
                version,
                size if isinstance(size, int) else None,
                str(self._attrs.get("fw_checksum") or ""),
                str(self._attrs.get("fw_checksum_algorithm") or ""),
            )
            if self._target is not None and target.key == self._target.key:
                return  # the same assignment again (attribute response after a reconnect)
            self._target = target
            self._orders = 0
            if self._title_mismatch(target):
                return
            if self._node_fw == version:
                self._done()
                return
            token = self._cfg.cloud.node_a_token
            if not token:
                self._fail("no access token configured for Node A")
                return
            url = (
                f"{self._cfg.cloud.http_base}/api/v1/{token}/firmware"
                f"?title={quote(title, safe='')}&version={quote(version, safe='')}"
            )
            self._phase = "downloading"
            self._report("DOWNLOADING")
        self._run(lambda: self._download(target, url))

    def on_node_status(self, node: str, status: dict[str, Any]) -> None:
        if node != NODE:
            return
        with self._router.lock:
            fw, title, ip = status.get("fw"), status.get("fw_title"), status.get("ip")
            self._node_fw = fw if isinstance(fw, str) else None
            self._node_title = title if isinstance(title, str) else None
            self._node_ip = ip if isinstance(ip, str) and ip else None
            if self._phase == "updating" and self._target is not None:
                if self._node_fw == self._target.version:
                    self._done()
                else:
                    self._fail(f"Node A came back on {self._node_fw} instead of {self._target.version}")
            elif self._phase in ("ready", "ordered"):
                self._dispatch()

    def on_fw_state(self, node: str, body: dict[str, Any]) -> None:
        if node != NODE:
            return
        state = body.get("fw_state")
        if state not in NODE_STATES:
            return
        with self._router.lock:
            error = body.get("fw_error")
            active = self._phase in ("ordered", "updating")
            if state == "FAILED":
                if active:
                    self._phase = "failed"
                self._report("FAILED", error if isinstance(error, str) else None)
                return
            if active:
                self._phase = "updating"
                self._since = self._clock()
            self._report("UPDATING")

    def tick(self) -> None:
        with self._router.lock:
            if self._phase in ("ordered", "updating") and self._clock() - self._since >= self._timeout:
                self._fail(f"timeout: Node A did not finish within {int(self._timeout)} s")

    # --- steps -------------------------------------------------------------------------

    def _download(self, target: Target, url: str) -> None:
        """Runs outside the router lock: the download can take a while."""
        data: bytes | None = None
        error: str | None = None
        try:
            data = self._fetch(url)
        except OtaError as exc:
            error = f"download failed: {exc}"
        except Exception as exc:  # never show str(exc): it may hold the URL and token
            error = f"download failed: {type(exc).__name__}"
        with self._router.lock:
            if self._target != target or self._phase != "downloading":
                return  # a newer assignment replaced this one
            if error is not None or data is None:
                self._fail(error or "download failed")
                return
            if target.size is not None and len(data) != target.size:
                self._fail(f"download incomplete: size {len(data)} B, expected {target.size} B")
                return
            self._report("DOWNLOADED")
            try:
                verify_checksum(data, target.algorithm, target.checksum)
                path = self._cfg.fw_dir / target.file_name
                part = path.with_suffix(".part")
                part.write_bytes(data)
                part.replace(path)
            except OtaError as exc:
                self._fail(str(exc))
                return
            except OSError as exc:
                self._fail(f"cannot store the package: {exc.strerror or type(exc).__name__}")
                return
            self._md5 = hashlib.md5(data).hexdigest()
            self._phase = "ready"
            self._report("VERIFIED")
            self._dispatch()

    def _dispatch(self) -> None:
        """Orders Node A to update, once its status (version, IP) is known."""
        target = self._target
        if target is None or self._node_ip is None:
            return
        if self._title_mismatch(target):
            return
        if self._node_fw == target.version:
            self._done()
            return
        if self._orders >= MAX_ORDERS:
            self._fail(f"Node A did not start the update after {MAX_ORDERS} orders")
            return
        try:
            host = self._cfg.public_host or local_ip_for(self._node_ip)
        except OSError:
            self._fail("cannot find this PC's LAN address; set public_host in config.yaml")
            return
        url = f"http://{host}:{self._cfg.http_port}/fw/{target.file_name}"
        self._router.publish_local(local_api.ota(url, target.version, self._md5))
        self._orders += 1
        self._phase = "ordered"
        self._since = self._clock()
        self._router.log_event("ota", self._device, f"order {self._orders} sent to node-a: {url}")
