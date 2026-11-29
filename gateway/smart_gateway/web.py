"""Local monitoring and control page (T10) and the firmware file server used by OTA."""

from __future__ import annotations

import asyncio
import hashlib
import json
import re
import threading
from pathlib import Path
from typing import Any

from fastapi import FastAPI, HTTPException, Query, Request
from fastapi.responses import FileResponse, StreamingResponse
from pydantic import BaseModel

from .router import Router
from .store import EventLog

STATIC = Path(__file__).resolve().parent / "static"
FW_NAME = re.compile(r"^[A-Za-z0-9._-]+\.bin$")
KEEPALIVE_S = 15


class CmdIn(BaseModel):
    node: str
    method: str
    params: Any = None


def create_app(router: Router, events: EventLog, fw_dir: Path) -> FastAPI:
    app = FastAPI(title="Smart Garden Gateway", docs_url=None, redoc_url=None)
    subscribers: set[tuple[asyncio.AbstractEventLoop, asyncio.Queue]] = set()
    subs_lock = threading.Lock()

    def offer(queue: asyncio.Queue, snapshot: dict) -> None:
        if queue.full():  # a slow browser only needs the latest state
            queue.get_nowait()
        queue.put_nowait(snapshot)

    def on_change(snapshot: dict) -> None:  # called from MQTT threads
        with subs_lock:
            targets = list(subscribers)
        for loop, queue in targets:
            loop.call_soon_threadsafe(offer, queue, snapshot)

    router.add_listener(on_change)

    @app.get("/")
    def index() -> FileResponse:
        return FileResponse(STATIC / "index.html", media_type="text/html")

    @app.get("/api/state")
    def state() -> dict:
        return router.snapshot()

    @app.get("/api/events")
    def recent_events(limit: int = Query(50, ge=1, le=1000)) -> list[dict]:
        return [e._asdict() for e in events.recent(limit)]

    @app.post("/api/cmd")
    def command(cmd: CmdIn) -> dict:
        try:
            return {"id": router.send_local_command(cmd.node, cmd.method, cmd.params if cmd.params is not None else {})}
        except KeyError:
            raise HTTPException(status_code=404, detail=f"unknown node {cmd.node}") from None

    @app.get("/api/stream")
    async def stream(request: Request) -> StreamingResponse:
        queue: asyncio.Queue = asyncio.Queue(maxsize=1)
        entry = (asyncio.get_running_loop(), queue)
        with subs_lock:
            subscribers.add(entry)

        async def events_gen():
            try:
                yield f"data: {json.dumps(router.snapshot())}\n\n"
                while not await request.is_disconnected():
                    try:
                        snapshot = await asyncio.wait_for(queue.get(), timeout=KEEPALIVE_S)
                        yield f"data: {json.dumps(snapshot)}\n\n"
                    except TimeoutError:
                        yield ": keep-alive\n\n"
            finally:
                with subs_lock:
                    subscribers.discard(entry)

        return StreamingResponse(events_gen(), media_type="text/event-stream", headers={"Cache-Control": "no-cache"})

    @app.get("/fw/{name}")
    def firmware(name: str) -> FileResponse:
        path = fw_dir / name
        if not FW_NAME.match(name) or not path.is_file():
            raise HTTPException(status_code=404)
        md5 = hashlib.md5(path.read_bytes()).hexdigest()
        return FileResponse(path, media_type="application/octet-stream", headers={"x-MD5": md5})

    return app
