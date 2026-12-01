"""Watch several boards' serial output live and keep a log (bench tool).

Made for the `probe` firmware (lines starting with "P "): it prints A0..A3
per board with a timestamp and flags a channel that moves far from its
starting level, so you can see a sensor react while you stimulate it.
Other lines are shown as they are.

Run with PlatformIO's Python (it ships pyserial):
  ~/.platformio/penv/Scripts/python.exe tools/serial_watch.py COM6 COM7 --log bench.log
Stop with Ctrl+C.
"""
import argparse
import re
import statistics
import threading
import time

import serial

A_RE = re.compile(r"\bA([0-3])=(\d+)")
D_RE = re.compile(r"D3\.\.D10=([01]+)")
FLAG_DELTA = 400  # raw counts (0..4095) away from the baseline


def watch(port: str, log, lock: threading.Lock, stop: threading.Event) -> None:
    baseline: dict[str, list[int]] = {}
    ser = None
    while not stop.is_set():
        if ser is None:
            try:
                ser = serial.Serial(port, 115200, timeout=0.5)
            except serial.SerialException:
                time.sleep(0.5)
                continue
        try:
            raw = ser.readline()
        except (serial.SerialException, OSError):
            ser.close()
            ser = None
            continue
        line = raw.decode("utf-8", errors="replace").strip()
        if not line:
            continue
        stamp = time.strftime("%H:%M:%S")
        if line.startswith("P "):
            values = {f"A{ch}": int(v) for ch, v in A_RE.findall(line)}
            flags = []
            for name, value in values.items():
                seen = baseline.setdefault(name, [])
                if len(seen) < 5:
                    seen.append(value)
                    continue
                if abs(value - statistics.median(seen)) >= FLAG_DELTA:
                    flags.append(name)
            digital = D_RE.search(line)
            shown = " ".join(f"{k}={v:4d}" for k, v in sorted(values.items()))
            out = f"{stamp} {port} {shown} D3..D10={digital.group(1) if digital else '?'}"
            if flags:
                out += "   << " + ",".join(flags) + " changed"
        else:
            out = f"{stamp} {port} {line}"
        with lock:
            print(out, flush=True)
            if log:
                log.write(f"{stamp} {port} {line}\n")
                log.flush()
    if ser:
        ser.close()


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("ports", nargs="+", help="serial ports, e.g. COM6 COM7")
    parser.add_argument("--log", help="append the raw lines to this file")
    args = parser.parse_args()

    log = open(args.log, "a", encoding="utf-8") if args.log else None
    lock, stop = threading.Lock(), threading.Event()
    threads = [threading.Thread(target=watch, args=(p, log, lock, stop), daemon=True) for p in args.ports]
    for t in threads:
        t.start()
    print(f"watching {', '.join(args.ports)} - Ctrl+C to stop", flush=True)
    try:
        while True:
            time.sleep(0.5)
    except KeyboardInterrupt:
        stop.set()
        for t in threads:
            t.join(timeout=2)
    if log:
        log.close()


if __name__ == "__main__":
    main()
