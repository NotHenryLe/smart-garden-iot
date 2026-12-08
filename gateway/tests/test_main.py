"""Console log of the gateway: CoreIOT puts device tokens in its URLs, and they must not be shown."""

from __future__ import annotations

import logging

import httpx
import pytest

from smart_gateway.__main__ import setup_logging

TOKEN = "node-a-secret-token"


@pytest.fixture(autouse=True)
def _restore_httpx_level():
    logger = logging.getLogger("httpx")
    level = logger.level
    yield
    logger.setLevel(level)


@pytest.mark.parametrize("verbose", [False, True])
def test_firmware_download_url_is_not_logged(verbose, caplog):
    caplog.set_level(logging.DEBUG if verbose else logging.INFO)
    setup_logging(verbose)

    transport = httpx.MockTransport(lambda request: httpx.Response(200, content=b"fw"))
    with httpx.Client(transport=transport) as client:
        client.get(
            f"https://app.coreiot.io/api/v1/{TOKEN}/firmware",
            params={"title": "garden-node-a", "version": "1.2.0"},
        )

    assert TOKEN not in caplog.text


def test_gateway_messages_are_still_logged(caplog):
    caplog.set_level(logging.INFO)
    setup_logging(False)

    logging.getLogger("smart_gateway.ota").info("OTA UPDATED garden-node-a 1.2.0")

    assert "OTA UPDATED garden-node-a 1.2.0" in caplog.text
