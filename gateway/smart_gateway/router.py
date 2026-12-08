"""Core gateway logic: routes messages between the local broker (nodes) and the
cloud (CoreIOT / ThingsBoard Gateway API). Transport-agnostic: the MQTT links
call on_*_message(); everything the router sends goes through two Publishers.
"""

from __future__ import annotations

import itertools
import json
import threading
import time
from collections.abc import Callable
from dataclasses import dataclass, field
from typing import Any, Protocol

from . import __version__, local_api, tb_api
from .config import GatewayConfig
from .store import EventLog, TelemetryBuffer

THRESHOLD_KEYS = ("soil_dry", "fan_on_c", "fan_full_c", "light_low", "light_from_h", "light_to_h", "tank_block",
                  "pump_max_s", "auto_min_interval_s")
# Shared attributes ThingsBoard sets when an OTA package is assigned to the device.
FW_KEYS = ("fw_title", "fw_version", "fw_size", "fw_checksum", "fw_checksum_algorithm")
GATEWAY_CONFIG_KEYS = ("report_interval_s",)
FLUSH_BATCH = 100


class Publisher(Protocol):
    def publish(self, topic: str, payload: bytes, qos: int = 1, retain: bool = False) -> bool: ...


@dataclass
class NodeState:
    device: str
    device_type: str
    online: bool = False
    last_seen: float = 0.0
    telemetry: dict[str, Any] = field(default_factory=dict)
    status: dict[str, Any] = field(default_factory=dict)


@dataclass
class PendingCmd:
    node: str
    device: str
    origin: str  # "cloud" or "local"
    rpc_id: int | None
    method: str
    deadline: float


class Router:
    def __init__(
        self,
        cfg: GatewayConfig,
        local: Publisher,
        cloud: Publisher,
        buffer: TelemetryBuffer,
        events: EventLog,
        clock: Callable[[], float] = time.time,
    ) -> None:
        self.cfg = cfg
        self._local = local
        self._cloud = cloud
        self._buffer = buffer
        self._events = events
        self._clock = clock
        self._lock = threading.RLock()
        self._nodes = {n: NodeState(s.device_name, s.device_type) for n, s in cfg.nodes.items()}
        self._pending: dict[int, PendingCmd] = {}
        self._cmd_ids = itertools.count(1)
        self._attr_req_ids = itertools.count(1)
        self._node_a_config: dict[str, Any] = {}
        self._cloud_connected = False
        self._started = clock()
        self._last_stats = clock()
        self._msgs_up = 0
        self._msgs_down = 0
        self._listeners: list[Callable[[dict], None]] = []
        self.ota_hook: Callable[[str, dict], None] | None = None
        self.node_status_hook: Callable[[str, dict], None] | None = None
        self.fw_state_hook: Callable[[str, dict], None] | None = None

    # --- helpers ---------------------------------------------------------------

    def _now_ms(self) -> int:
        return int(self._clock() * 1000)

    def _event(self, kind: str, device: str, message: str) -> None:
        self._events.add(kind, device, message, self._now_ms())

    def _send_cloud(self, msg: tb_api.Msg) -> bool:
        if not self._cloud_connected:
            return False
        ok = self._cloud.publish(msg.topic, msg.payload, 1, msg.retain)
        if ok:
            self._msgs_up += 1
        return ok

    def _send_local(self, msg: tb_api.Msg) -> bool:
        return self._local.publish(msg.topic, msg.payload, 1, msg.retain)

    def _online_devices(self) -> list[str]:
        return [s.device for s in self._nodes.values() if s.online]

    def _publish_device_list(self) -> None:
        self._send_cloud(
            tb_api.me_attributes(
                {"devices": self._online_devices(), "target": self.cfg.cloud.name, "gateway_version": __version__}
            )
        )

    def _point(self, device: str, ts_ms: int, values: dict[str, Any]) -> None:
        """Publishes one telemetry point, or buffers it to keep the order intact."""
        if self._cloud_connected and len(self._buffer) == 0:
            if self._send_cloud(tb_api.telemetry({device: [(ts_ms, values)]})):
                return
        self._buffer.push(device, ts_ms, values)

    def _mark_online(self, node: str) -> None:
        st = self._nodes[node]
        st.last_seen = self._clock()
        if st.online:
            return
        st.online = True
        self._event("online", st.device, f"{node} online")
        self._send_cloud(tb_api.connect(st.device, st.device_type))
        self._publish_device_list()

    def _mark_offline(self, node: str, reason: str) -> None:
        st = self._nodes[node]
        if not st.online:
            return
        st.online = False
        self._event("offline", st.device, f"{node} offline ({reason})")
        self._send_cloud(tb_api.disconnect(st.device))
        self._publish_device_list()

    def _request_node_a_config(self) -> None:
        device = self.cfg.device_of("node-a")
        if device:
            self._send_cloud(tb_api.attr_request(next(self._attr_req_ids), device, THRESHOLD_KEYS + FW_KEYS))

    def _merge_node_a_config(self, values: dict[str, Any]) -> None:
        if values:
            self._node_a_config.update(values)
            self._send_local(local_api.config(dict(self._node_a_config)))

    def _reply(self, pending: PendingCmd, data: dict[str, Any]) -> None:
        if pending.origin == "cloud" and pending.rpc_id is not None:
            self._send_cloud(tb_api.rpc_reply(pending.device, pending.rpc_id, data))
        else:
            outcome = "ok" if data.get("ok") else data.get("error", "failed")
            self._event("local_cmd", pending.device, f"{pending.method}: {outcome}")

    def _notify(self) -> None:
        if not self._listeners:
            return
        snap = self.snapshot()
        for fn in list(self._listeners):
            fn(snap)

    # --- local side --------------------------------------------------------------

    def on_local_message(self, topic: str, payload: bytes) -> None:
        with self._lock:
            parsed = local_api.parse_topic(topic)
            if parsed is None:
                return
            node, kind = parsed
            if node not in self._nodes:
                self._event("bad_payload", node, f"unknown node on {topic}")
                return
            try:
                body = json.loads(payload)
                if not isinstance(body, dict):
                    raise ValueError("not a JSON object")
            except ValueError as exc:
                self._event("bad_payload", self._nodes[node].device, f"{topic}: {exc}")
                return
            handler = {
                "telemetry": self._on_telemetry,
                "status": self._on_status,
                "cmd/resp": self._on_cmd_resp,
                "event": self._on_node_event,
                "fw_state": self._on_fw_state,
            }[kind]
            handler(node, body)
        self._notify()

    def _on_telemetry(self, node: str, body: dict[str, Any]) -> None:
        self._mark_online(node)
        st = self._nodes[node]
        ts = body.pop("ts", None)
        ts_ms = ts if isinstance(ts, int) and ts > 0 else self._now_ms()
        st.telemetry.update(body)
        self._point(st.device, ts_ms, body)

    def _on_status(self, node: str, body: dict[str, Any]) -> None:
        st = self._nodes[node]
        if body.get("online") is False:
            st.status = body
            self._mark_offline(node, "status")
            return
        self._mark_online(node)
        st.status = body
        if "fw" in body:
            fw = {"current_fw_version": body["fw"]}
            if "fw_title" in body:
                fw["current_fw_title"] = body["fw_title"]
            self._point(st.device, self._now_ms(), fw)
        if self.node_status_hook:
            self.node_status_hook(node, body)

    def _on_cmd_resp(self, node: str, body: dict[str, Any]) -> None:
        self._mark_online(node)
        pending = self._pending.pop(body.get("id"), None) if isinstance(body.get("id"), int) else None
        if pending is None:
            return  # late or duplicate reply
        data: dict[str, Any] = {"ok": bool(body.get("ok"))}
        for key in ("error", "result"):
            if key in body:
                data[key] = body[key]
        self._reply(pending, data)

    def _on_node_event(self, node: str, body: dict[str, Any]) -> None:
        self._mark_online(node)
        detail = ", ".join(f"{k}={v}" for k, v in body.items() if k != "type")
        self._event(str(body.get("type", "event")), self._nodes[node].device, detail or node)

    def _on_fw_state(self, node: str, body: dict[str, Any]) -> None:
        self._mark_online(node)
        if self.fw_state_hook:
            self.fw_state_hook(node, body)

    # --- cloud side --------------------------------------------------------------

    def on_cloud_message(self, topic: str, payload: bytes) -> None:
        with self._lock:
            self._msgs_down += 1
            try:
                if topic == tb_api.GW_RPC:
                    self._on_cloud_rpc(tb_api.parse_rpc(payload))
                elif topic == tb_api.GW_ATTRIBUTES:
                    self._on_attr_update(tb_api.parse_attr_update(payload))
                elif topic == tb_api.GW_ATTR_RESPONSE:
                    self._on_attr_response(tb_api.parse_attr_response(payload))
                elif topic == tb_api.ME_ATTRIBUTES:
                    self._on_gateway_attributes(json.loads(payload))
                elif topic.startswith(tb_api.ME_RPC_REQUEST_PREFIX):
                    self._on_gateway_rpc(topic[len(tb_api.ME_RPC_REQUEST_PREFIX) :], json.loads(payload))
            except (tb_api.ProtocolError, ValueError, AttributeError) as exc:
                self._event("bad_payload", "cloud", f"{topic}: {exc}")
                return
        self._notify()

    def _on_cloud_rpc(self, rpc: tb_api.GwRpc) -> None:
        node = self.cfg.node_of(rpc.device)
        if node is None:
            self._send_cloud(tb_api.rpc_reply(rpc.device, rpc.id, {"ok": False, "error": "unknown device"}))
            return
        if not self._nodes[node].online:
            self._send_cloud(tb_api.rpc_reply(rpc.device, rpc.id, {"ok": False, "error": "node offline"}))
            return
        cmd_id = next(self._cmd_ids)
        self._pending[cmd_id] = PendingCmd(
            node, rpc.device, "cloud", rpc.id, rpc.method, self._clock() + self.cfg.rpc_timeout_s
        )
        self._send_local(local_api.cmd(node, cmd_id, rpc.method, rpc.params))

    def _shared_attributes(self, device: str, values: dict[str, Any]) -> None:
        fw = {k: v for k, v in values.items() if k.startswith("fw_")}
        if fw and self.ota_hook:
            self.ota_hook(device, fw)
        if device == self.cfg.device_of("node-a"):
            self._merge_node_a_config({k: v for k, v in values.items() if k in THRESHOLD_KEYS})

    def _on_attr_update(self, update: tb_api.AttrUpdate) -> None:
        self._shared_attributes(update.device, update.values)

    def _on_attr_response(self, resp: tb_api.AttrResponse) -> None:
        self._shared_attributes(resp.device, resp.values)

    def _on_gateway_attributes(self, body: Any) -> None:
        if isinstance(body, dict):
            shared = body.get("shared", body)  # update pushes are flat; responses wrap in "shared"
            self._merge_node_a_config({k: v for k, v in shared.items() if k in GATEWAY_CONFIG_KEYS})

    def _on_gateway_rpc(self, request_id: str, body: Any) -> None:
        method = body.get("method") if isinstance(body, dict) else None
        if method == "listDevices":
            data: dict[str, Any] = {"devices": self._online_devices()}
        elif method == "resyncConfig":
            self._request_node_a_config()
            data = {"ok": True}
        else:
            data = {"ok": False, "error": f"unknown method {method}"}
        self._send_cloud(tb_api.me_rpc_response(request_id, data))

    def on_cloud_connected(self) -> None:
        with self._lock:
            self._cloud_connected = True
            self._last_stats = self._clock()
            self._event("cloud", self.cfg.cloud.name, "connected")
            for st in self._nodes.values():
                if st.online:
                    self._send_cloud(tb_api.connect(st.device, st.device_type))
            self._request_node_a_config()
            self._publish_device_list()
        self._notify()

    def on_cloud_disconnected(self) -> None:
        with self._lock:
            if self._cloud_connected:
                self._event("cloud", self.cfg.cloud.name, "disconnected")
            self._cloud_connected = False
        self._notify()

    @property
    def cloud_connected(self) -> bool:
        return self._cloud_connected

    # --- periodic work ----------------------------------------------------------------

    def tick(self) -> None:
        changed = False
        with self._lock:
            now = self._clock()
            for cmd_id, p in list(self._pending.items()):
                if now >= p.deadline:
                    del self._pending[cmd_id]
                    self._event("rpc_timeout", p.device, f"{p.method} (cmd {cmd_id}) got no reply")
                    self._reply(p, {"ok": False, "error": "timeout"})
                    changed = True
            for node, st in self._nodes.items():
                if st.online and now - st.last_seen >= self.cfg.node_offline_s:
                    self._mark_offline(node, "silent")
                    changed = True
            if self._cloud_connected:
                changed |= self._flush()
                if now - self._last_stats >= self.cfg.stats_interval_s:
                    self._last_stats = now
                    self._send_cloud(tb_api.me_telemetry(self._stats(nodes_online=True)))
        if changed:
            self._notify()

    def _flush(self) -> bool:
        points = self._buffer.peek(FLUSH_BATCH)
        if not points:
            return False
        grouped: dict[str, list[tuple[int, dict]]] = {}
        for p in points:
            grouped.setdefault(p.device, []).append((p.ts_ms, p.values))
        if self._send_cloud(tb_api.telemetry(grouped)):
            self._buffer.ack(p.id for p in points)
            return True
        return False

    def _stats(self, nodes_online: bool = False) -> dict[str, Any]:
        stats: dict[str, Any] = {}
        if nodes_online:
            stats["nodes_online"] = len(self._online_devices())
        stats.update(
            msgs_up=self._msgs_up,
            msgs_down=self._msgs_down,
            buffer_len=len(self._buffer),
            uptime_s=int(self._clock() - self._started),
        )
        return stats

    # --- API for the local UI and the OTA manager --------------------------------------

    def send_local_command(self, node: str, method: str, params: Any) -> int:
        with self._lock:
            if node not in self._nodes:
                raise KeyError(node)
            cmd_id = next(self._cmd_ids)
            st = self._nodes[node]
            self._pending[cmd_id] = PendingCmd(
                node, st.device, "local", None, method, self._clock() + self.cfg.rpc_timeout_s
            )
            self._send_local(local_api.cmd(node, cmd_id, method, params))
        self._notify()
        return cmd_id

    def report_device_telemetry(self, device: str, values: dict[str, Any]) -> None:
        """Telemetry produced by the gateway for a device (OTA progress); also shown locally."""
        with self._lock:
            node = self.cfg.node_of(device)
            if node is not None:
                self._nodes[node].telemetry.update(values)
            self._point(device, self._now_ms(), dict(values))
        self._notify()

    def log_event(self, kind: str, device: str, message: str) -> None:
        with self._lock:
            self._event(kind, device, message)

    @property
    def lock(self) -> threading.RLock:
        """The router's lock; the OTA manager shares it so the two never deadlock."""
        return self._lock

    def publish_local(self, msg: tb_api.Msg) -> bool:
        with self._lock:
            return self._send_local(msg)

    def add_listener(self, fn: Callable[[dict], None]) -> None:
        with self._lock:
            self._listeners.append(fn)

    def snapshot(self) -> dict[str, Any]:
        with self._lock:
            return {
                "cloud_connected": self._cloud_connected,
                "target": self.cfg.cloud.name,
                "nodes": {
                    node: {
                        "device": st.device,
                        "online": st.online,
                        "last_seen_ms": int(st.last_seen * 1000) if st.last_seen else None,
                        "telemetry": dict(st.telemetry),
                        "status": dict(st.status),
                    }
                    for node, st in self._nodes.items()
                },
                "stats": self._stats(),
                "pending_rpcs": len(self._pending),
                "config": dict(self._node_a_config),
            }
