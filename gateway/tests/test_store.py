from smart_gateway.store import EventLog, TelemetryBuffer


def test_peek_returns_oldest_first():
    buf = TelemetryBuffer(":memory:")
    buf.push("A", 1000, {"t": 1})
    buf.push("B", 900, {"t": 2})
    buf.push("A", 1100, {"t": 3})
    points = buf.peek()
    assert [(p.device, p.ts_ms, p.values) for p in points] == [
        ("A", 1000, {"t": 1}),
        ("B", 900, {"t": 2}),
        ("A", 1100, {"t": 3}),
    ]
    assert len(buf) == 3
    assert len(buf.peek(limit=2)) == 2


def test_ack_removes_only_given_ids():
    buf = TelemetryBuffer(":memory:")
    for i in range(3):
        buf.push("A", i, {"i": i})
    first, second, third = buf.peek()
    buf.ack([first.id, third.id])
    assert [p.values for p in buf.peek()] == [{"i": 1}]
    assert len(buf) == 1
    buf.ack([])
    assert len(buf) == 1


def test_survives_reopen(tmp_path):
    path = tmp_path / "data" / "buffer.sqlite"
    buf = TelemetryBuffer(path)
    buf.push("A", 1, {"x": 1.5})
    buf.close()
    reopened = TelemetryBuffer(path)
    assert len(reopened) == 1
    assert reopened.peek()[0].values == {"x": 1.5}
    reopened.close()


def test_event_log_newest_first_and_capped():
    log = EventLog(":memory:")
    for i in range(5010):
        log.add("kind", "dev", f"m{i}", i)
    recent = log.recent(limit=3)
    assert [e.message for e in recent] == ["m5009", "m5008", "m5007"]
    assert recent[0].ts_ms == 5009 and recent[0].kind == "kind" and recent[0].device == "dev"
    assert len(log.recent(limit=10000)) == 5000
