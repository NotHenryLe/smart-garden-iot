"""Command line entry point: python -m smart_gateway [--target coreiot|local]."""

from __future__ import annotations

import argparse
import logging
import sys
import threading
from pathlib import Path

from .app import GatewayApp
from .config import ConfigError


def setup_logging(verbose: bool) -> None:
    logging.basicConfig(
        level=logging.DEBUG if verbose else logging.INFO,
        format="%(asctime)s %(levelname)s %(name)s: %(message)s",
    )
    # httpx logs every request URL at INFO, and CoreIOT's device API puts the device token in
    # the URL (OTA download: /api/v1/<token>/firmware). Only its warnings are shown.
    logging.getLogger("httpx").setLevel(logging.WARNING)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="smart_gateway", description="Smart-garden IoT gateway")
    parser.add_argument("--config", type=Path, default=None, help="config.yaml (default: gateway/config.yaml)")
    parser.add_argument("--target", choices=["coreiot", "local"], default=None, help="cloud target")
    parser.add_argument("--env-file", type=Path, default=None, help=".env with tokens (default: next to config)")
    parser.add_argument("-v", "--verbose", action="store_true")
    args = parser.parse_args(argv)

    setup_logging(args.verbose)
    try:
        app = GatewayApp.from_files(args.config, args.env_file, args.target)
    except ConfigError as exc:
        print(f"configuration error: {exc}", file=sys.stderr)
        return 2

    app.start()
    try:
        threading.Event().wait()
    except KeyboardInterrupt:
        pass
    finally:
        app.stop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
