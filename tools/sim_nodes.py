"""Simulates Node A and Node B on the local MQTT broker, speaking exactly the
firmware's message formats (firmware/lib/garden_msgs). Lets the gateway, the
rule chain and the dashboards be developed and tested without hardware.

    python tools/sim_nodes.py --host localhost --port 1885
    python tools/sim_nodes.py --temp 36          # force a high temperature (alarm test)
    python tools/sim_nodes.py --flame            # Node B reports a flame (Fire detected)
    python tools/sim_nodes.py --air-ratio 2.2    # Node B reports bad air (Poor air)
"""

from __future__ import annotations

import argparse
import json
import random
import threading
import time
from typing import Any

import paho.mqtt.client as mqtt

FW_TITLE = "garden-node-a"
FW_VERSION = "1.0.0"


class SimNodes:
    def __init__(
        self,
        host: str = "localhost",
        port: int = 1885,
        node_a_interval: float = 2.0,
        node_b_interval: float = 2.0,
        ts_offset_s: float = 0.0,
        seed: int | None = None,
    ) -> None:
        self.host, self.port = host, port
        self.node_a_interval, self.node_b_interval = node_a_interval, node_b_interval
        self.ts_offset_s = ts_offset_s  # shifts telemetry timestamps (e.g. to simulate night)
        self.rng = random.Random(seed)
        self.lock = threading.Lock()
        self.a: dict[str, Any] = {
            "temperature": 28.0,
            "humidity": 70,
            "light": 55,
            "soil": 45,
            "tank_pct": 80,
            "pump": False,
            "pump_ready": True,
            "fan": 0,
            "grow_light": False,
            "mode": "auto",
            "rssi": -60,
            "sim": "",
        }
        self.b: dict[str, Any] = {
            "tank_pct": 80,
            "tank_cm": 5.4,
            "motion": False,
            "motion_count": 0,
            "shade": 90,
            "espnow_loss_pct": 0.0,
            "espnow_rx": 0,
            "espnow_lost": 0,
            "flame": False,
            "flame_raw": 4095,
            "air_mv": 45,
            "sim": "",
            "air_ratio": 1.0,
        }
        self.force_a: dict[str, Any] = {}  # values pinned by a test or the CLI
        self.force_b: dict[str, Any] = {}
        self.node_b_enabled = True  # False = Node B goes silent (offline tests)
        self.config: dict[str, Any] = {}
        self.commands: list[tuple[str, str, Any]] = []
        self.pump_until = 0.0
        self._stop = threading.Event()
        self._thread: threading.Thread | None = None
        self.client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=f"sg-sim-{self.rng.randint(0, 99999)}")
        self.client.will_set("garden/node-a/status", b'{"online":false}', qos=1, retain=True)
        self.client.on_connect = self._on_connect
        self.client.on_message = self._on_message

    # --- MQTT -------------------------------------------------------------------

    def _pub(self, topic: str, body: dict[str, Any], retain: bool = False) -> None:
        self.client.publish(topic, json.dumps(body), qos=1, retain=retain)

    def _on_connect(self, client, userdata, flags, reason_code, properties) -> None:
        for topic in ("garden/node-a/cmd", "garden/node-b/cmd", "garden/node-a/config"):
            client.subscribe(topic, qos=1)
        self._pub("garden/node-a/status", {"online": True, "fw": FW_VERSION, "fw_title": FW_TITLE, "ip": "sim"}, True)
        self._pub("garden/node-b/status", {"online": True}, True)

    def _on_message(self, client, userdata, msg) -> None:
        node = msg.topic.split("/")[1]
        try:
            body = json.loads(msg.payload)
        except ValueError:
            return
        if msg.topic.endswith("/config"):
            with self.lock:
                self.config.update(body)
            return
        method, params, cmd_id = body.get("method"), body.get("params"), body.get("id")
        with self.lock:
            self.commands.append((node, method, params))
            reply = self._execute(node, method, params)
        reply["id"] = cmd_id
        self._pub(f"garden/{node}/cmd/resp", reply)

    def _execute(self, node: str, method: str, params: Any) -> dict[str, Any]:
        p = params if isinstance(params, dict) else {}
        if node == "node-a":
            if method == "setPump":
                on = params if isinstance(params, bool) else p.get("on")
                if on and self.a["tank_pct"] < self.config.get("tank_block", 10):
                    return {"ok": False, "error": "tank_low"}
                self.a["pump"] = bool(on)
                self.pump_until = time.time() + p.get("duration", 15) if on else 0
                return {"ok": True}
            if method == "setFan":
                self.a["fan"] = params if isinstance(params, int) else p.get("level", 0)
                return {"ok": True}
            if method == "setGrowLight":
                self.a["grow_light"] = params if isinstance(params, bool) else bool(p.get("on"))
                return {"ok": True}
            if method == "setMode":
                self.a["mode"] = params if isinstance(params, str) else p.get("mode", "auto")
                return {"ok": True}
            if method == "getState":
                return {"ok": True, "result": dict(self.a)}
        if node == "node-b":
            if method == "setShade":
                self.b["shade"] = params if isinstance(params, int) else p.get("angle", 90)
                return {"ok": True}
            if method == "buzz":
                return {"ok": True}
        return {"ok": False, "error": "bad_params"}

    # --- simulation loop -----------------------------------------------------------

    def _ts(self) -> int:
        return int((time.time() + self.ts_offset_s) * 1000)

    def _step_a(self) -> None:
        a = self.a
        if a["pump"] and time.time() >= self.pump_until:
            a["pump"] = False
        a["temperature"] = round(min(40.0, max(15.0, a["temperature"] + self.rng.uniform(-0.3, 0.3))), 1)
        a["humidity"] = int(min(95, max(30, a["humidity"] + self.rng.randint(-1, 1))))
        a["light"] = int(min(100, max(0, a["light"] + self.rng.randint(-2, 2))))
        if a["pump"]:
            a["soil"] = min(100, a["soil"] + 3)
            self.b["tank_pct"] = max(0, self.b["tank_pct"] - 1)
        else:
            a["soil"] = max(0, a["soil"] - self.rng.choice([0, 0, 1]))
        a["tank_pct"] = self.b["tank_pct"]
        a["pump_ready"] = a["tank_pct"] >= self.config.get("tank_block", 10)
        a.update(self.force_a)

    def _step_b(self) -> None:
        b = self.b
        b["motion"] = self.rng.random() < 0.05
        if b["motion"]:
            b["motion_count"] += 1
        b["tank_cm"] = round(15.0 - b["tank_pct"] * 0.12, 1)
        b["espnow_rx"] += 1
        b["air_mv"] = int(min(1750, max(30, b["air_mv"] + self.rng.randint(-2, 2))))
        b["air_ratio"] = round(b["air_mv"] / 45, 2)
        b.update(self.force_b)

    def _loop(self) -> None:
        next_a = next_b = time.time()
        while not self._stop.wait(0.1):
            now = time.time()
            with self.lock:
                if now >= next_a:
                    next_a = now + self.node_a_interval
                    self._step_a()
                    self._pub("garden/node-a/telemetry", {"ts": self._ts(), **self.a})
                if now >= next_b and self.node_b_enabled:
                    next_b = now + self.node_b_interval
                    self._step_b()
                    self._pub("garden/node-b/telemetry", {"ts": self._ts(), **self.b})

    def publish_motion(self) -> None:
        with self.lock:
            self.b["motion"] = True
            self.b["motion_count"] += 1
            self._pub("garden/node-b/event", {"type": "motion"})
            self._pub("garden/node-b/telemetry", {"ts": self._ts(), **self.b})

    def start(self) -> None:
        self.client.connect(self.host, self.port, keepalive=30)
        self.client.loop_start()
        self._thread = threading.Thread(target=self._loop, name="sim-nodes", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._stop.set()
        if self._thread:
            self._thread.join(timeout=2)
        self._pub("garden/node-a/status", {"online": False}, True)
        self._pub("garden/node-b/status", {"online": False}, True)
        time.sleep(0.2)
        self.client.disconnect()
        self.client.loop_stop()


def main() -> None:
    parser = argparse.ArgumentParser(description="Simulate Node A and Node B on the local broker")
    parser.add_argument("--host", default="localhost")
    parser.add_argument("--port", type=int, default=1885)
    parser.add_argument("--interval-a", type=float, default=10.0)
    parser.add_argument("--interval-b", type=float, default=5.0)
    parser.add_argument("--temp", type=float, help="pin Node A temperature")
    parser.add_argument("--soil", type=int, help="pin Node A soil moisture")
    parser.add_argument("--tank", type=int, help="start Node B tank level")
    parser.add_argument("--flame", action="store_true", help="Node B reports a flame (Fire detected alarm)")
    parser.add_argument("--air-ratio", type=float, help="pin Node B air_ratio (> 1.5 raises Poor air)")
    args = parser.parse_args()

    sim = SimNodes(args.host, args.port, args.interval_a, args.interval_b)
    if args.temp is not None:
        sim.force_a["temperature"] = args.temp
    if args.soil is not None:
        sim.force_a["soil"] = args.soil
    if args.tank is not None:
        sim.b["tank_pct"] = args.tank
    if args.flame:
        sim.force_b.update({"flame": True, "flame_raw": 900})
    if args.air_ratio is not None:
        sim.force_b["air_ratio"] = args.air_ratio
    sim.start()
    print(f"simulating node-a/node-b on {args.host}:{args.port} — Ctrl-C to stop")
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        sim.stop()


if __name__ == "__main__":
    main()
