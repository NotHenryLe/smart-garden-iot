"""Wires configuration, stores, MQTT links and the router into a running gateway."""

from __future__ import annotations

import logging
import os
import threading
from collections.abc import Mapping
from pathlib import Path

import uvicorn
from dotenv import dotenv_values

from . import local_api, tb_api
from .config import GatewayConfig, load_config
from .links import MqttLink
from .ota import OtaManager
from .router import Router
from .store import EventLog, TelemetryBuffer
from .web import create_app

log = logging.getLogger(__name__)

PACKAGE_ROOT = Path(__file__).resolve().parent.parent  # the gateway/ folder
TICK_S = 0.5
CLOUD_SUBSCRIPTIONS = [
    tb_api.GW_RPC,
    tb_api.GW_ATTRIBUTES,
    tb_api.GW_ATTR_RESPONSE,
    tb_api.ME_ATTRIBUTES,
    tb_api.ME_RPC_REQUEST,
]


class GatewayApp:
    def __init__(self, cfg: GatewayConfig) -> None:
        self.cfg = cfg
        self.buffer = TelemetryBuffer(cfg.buffer_path)
        self.events = EventLog(cfg.buffer_path.with_name("events.sqlite"))
        self.local = MqttLink(
            "local",
            cfg.local_host,
            cfg.local_port,
            "sg-gateway-local",
            None,
            list(local_api.SUBSCRIPTIONS),
            on_message=lambda t, p: self.router.on_local_message(t, p),
        )
        self.cloud = MqttLink(
            f"cloud:{cfg.cloud.name}",
            cfg.cloud.host,
            cfg.cloud.mqtt_port,
            f"sg-gateway-{cfg.cloud.name}",
            cfg.cloud.gateway_token,
            CLOUD_SUBSCRIPTIONS,
            on_message=lambda t, p: self.router.on_cloud_message(t, p),
            on_connect=lambda: self.router.on_cloud_connected(),
            on_disconnect=lambda: self.router.on_cloud_disconnected(),
        )
        self.router = Router(cfg, self.local, self.cloud, self.buffer, self.events)
        cfg.fw_dir.mkdir(parents=True, exist_ok=True)
        self.ota = OtaManager(self.router, cfg)
        self.web = create_app(self.router, self.events, cfg.fw_dir)
        self._server = uvicorn.Server(uvicorn.Config(self.web, host="0.0.0.0", port=cfg.http_port, log_level="warning"))
        self._stop = threading.Event()
        self._ticker: threading.Thread | None = None
        self._web_thread: threading.Thread | None = None

    @classmethod
    def from_files(
        cls,
        config_path: Path | None = None,
        env_file: Path | None = None,
        target: str | None = None,
        env: Mapping[str, str] | None = None,
    ) -> GatewayApp:
        config_path = config_path or PACKAGE_ROOT / "config.yaml"
        env_file = env_file or config_path.parent / ".env"
        merged: dict[str, str] = dict(os.environ)
        if env_file.exists():
            merged.update({k: v for k, v in dotenv_values(env_file).items() if v})
        if env:
            merged.update(env)
        return cls(load_config(config_path, merged, target))

    def _tick_loop(self) -> None:
        while not self._stop.wait(TICK_S):
            try:
                self.router.tick()
                self.ota.tick()
            except Exception:
                log.exception("router tick failed")

    def start(self) -> None:
        self.local.start()
        self.cloud.start()
        self._ticker = threading.Thread(target=self._tick_loop, name="router-tick", daemon=True)
        self._ticker.start()
        self._web_thread = threading.Thread(target=self._server.run, name="web", daemon=True)
        self._web_thread.start()
        log.info("gateway started (target %s), local page on port %s", self.cfg.cloud.name, self.cfg.http_port)

    def stop(self) -> None:
        self._stop.set()
        self._server.should_exit = True
        if self._web_thread:
            self._web_thread.join(timeout=5)
        if self._ticker:
            self._ticker.join(timeout=2)
        self.cloud.stop()
        self.local.stop()
        self.buffer.close()
        self.events.close()
