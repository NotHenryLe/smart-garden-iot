"""SQLite-backed store-and-forward buffer for telemetry and a capped event log."""

from __future__ import annotations

import json
import sqlite3
import threading
from collections.abc import Iterable
from pathlib import Path
from typing import Any, NamedTuple

EVENT_LOG_CAP = 5000


def _connect(path: Path | str) -> sqlite3.Connection:
    if str(path) != ":memory:":
        Path(path).parent.mkdir(parents=True, exist_ok=True)
    return sqlite3.connect(str(path), check_same_thread=False)


class BufferedPoint(NamedTuple):
    id: int
    device: str
    ts_ms: int
    values: dict[str, Any]


class TelemetryBuffer:
    """Telemetry waiting for the cloud link, kept in arrival order."""

    def __init__(self, path: Path | str) -> None:
        self._lock = threading.Lock()
        self._db = _connect(path)
        with self._db:
            self._db.execute(
                "CREATE TABLE IF NOT EXISTS points ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT, device TEXT NOT NULL, ts_ms INTEGER NOT NULL, values_json TEXT NOT NULL)"
            )

    def push(self, device: str, ts_ms: int, values: dict[str, Any]) -> None:
        with self._lock, self._db:
            self._db.execute(
                "INSERT INTO points (device, ts_ms, values_json) VALUES (?, ?, ?)", (device, ts_ms, json.dumps(values))
            )

    def peek(self, limit: int = 100) -> list[BufferedPoint]:
        with self._lock:
            rows = self._db.execute(
                "SELECT id, device, ts_ms, values_json FROM points ORDER BY id LIMIT ?", (limit,)
            ).fetchall()
        return [BufferedPoint(r[0], r[1], r[2], json.loads(r[3])) for r in rows]

    def ack(self, ids: Iterable[int]) -> None:
        ids = list(ids)
        if not ids:
            return
        with self._lock, self._db:
            self._db.executemany("DELETE FROM points WHERE id = ?", [(i,) for i in ids])

    def __len__(self) -> int:
        with self._lock:
            return self._db.execute("SELECT COUNT(*) FROM points").fetchone()[0]

    def close(self) -> None:
        with self._lock:
            self._db.close()


class Event(NamedTuple):
    ts_ms: int
    kind: str
    device: str
    message: str


class EventLog:
    """Gateway events (node online/offline, RPC timeouts, bad payloads...), newest kept."""

    def __init__(self, path: Path | str) -> None:
        self._lock = threading.Lock()
        self._db = _connect(path)
        with self._db:
            self._db.execute(
                "CREATE TABLE IF NOT EXISTS events ("
                "id INTEGER PRIMARY KEY AUTOINCREMENT, ts_ms INTEGER, kind TEXT, device TEXT, message TEXT)"
            )

    def add(self, kind: str, device: str, message: str, ts_ms: int) -> None:
        with self._lock, self._db:
            cur = self._db.execute(
                "INSERT INTO events (ts_ms, kind, device, message) VALUES (?, ?, ?, ?)", (ts_ms, kind, device, message)
            )
            self._db.execute("DELETE FROM events WHERE id <= ?", (cur.lastrowid - EVENT_LOG_CAP,))

    def recent(self, limit: int = 50) -> list[Event]:
        with self._lock:
            rows = self._db.execute(
                "SELECT ts_ms, kind, device, message FROM events ORDER BY id DESC LIMIT ?", (limit,)
            ).fetchall()
        return [Event(*r) for r in rows]

    def close(self) -> None:
        with self._lock:
            self._db.close()
