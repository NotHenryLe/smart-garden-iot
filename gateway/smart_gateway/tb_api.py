"""ThingsBoard Gateway MQTT API (used by CoreIOT): message builders and parsers.

Reference: https://thingsboard.io/docs/reference/gateway-mqtt-api/
"""

from __future__ import annotations

import json
from collections.abc import Mapping, Sequence
from typing import Any, NamedTuple

GW_CONNECT = "v1/gateway/connect"
GW_DISCONNECT = "v1/gateway/disconnect"
GW_TELEMETRY = "v1/gateway/telemetry"
GW_ATTRIBUTES = "v1/gateway/attributes"
GW_ATTR_REQUEST = "v1/gateway/attributes/request"
GW_ATTR_RESPONSE = "v1/gateway/attributes/response"
GW_RPC = "v1/gateway/rpc"
ME_TELEMETRY = "v1/devices/me/telemetry"
ME_ATTRIBUTES = "v1/devices/me/attributes"
ME_RPC_REQUEST = "v1/devices/me/rpc/request/+"
ME_RPC_REQUEST_PREFIX = "v1/devices/me/rpc/request/"
ME_RPC_RESPONSE_PREFIX = "v1/devices/me/rpc/response/"


class Msg(NamedTuple):
    topic: str
    payload: bytes
    retain: bool = False


class ProtocolError(ValueError):
    """A message from the platform does not have the expected shape."""


class GwRpc(NamedTuple):
    device: str
    id: int
    method: str
    params: Any


class AttrUpdate(NamedTuple):
    device: str
    values: dict[str, Any]


class AttrResponse(NamedTuple):
    req_id: int
    device: str
    values: dict[str, Any]


def _msg(topic: str, body: Any) -> Msg:
    return Msg(topic, json.dumps(body, separators=(",", ":")).encode())


def _load_object(payload: bytes) -> dict[str, Any]:
    try:
        body = json.loads(payload)
    except (ValueError, UnicodeDecodeError) as exc:
        raise ProtocolError(f"invalid JSON: {exc}") from exc
    if not isinstance(body, dict):
        raise ProtocolError("expected a JSON object")
    return body


def connect(device: str, device_type: str) -> Msg:
    return _msg(GW_CONNECT, {"device": device, "type": device_type})


def disconnect(device: str) -> Msg:
    return _msg(GW_DISCONNECT, {"device": device})


def telemetry(points: Mapping[str, Sequence[tuple[int, Mapping[str, Any]]]]) -> Msg:
    body = {dev: [{"ts": ts, "values": dict(values)} for ts, values in pts] for dev, pts in points.items()}
    return _msg(GW_TELEMETRY, body)


def attributes(device: str, values: Mapping[str, Any]) -> Msg:
    return _msg(GW_ATTRIBUTES, {device: dict(values)})


def attr_request(req_id: int, device: str, keys: Sequence[str]) -> Msg:
    return _msg(GW_ATTR_REQUEST, {"id": req_id, "device": device, "client": False, "keys": list(keys)})


def rpc_reply(device: str, rpc_id: int, data: Mapping[str, Any]) -> Msg:
    return _msg(GW_RPC, {"device": device, "id": rpc_id, "data": dict(data)})


def me_telemetry(values: Mapping[str, Any]) -> Msg:
    return _msg(ME_TELEMETRY, dict(values))


def me_attributes(values: Mapping[str, Any]) -> Msg:
    return _msg(ME_ATTRIBUTES, dict(values))


def me_rpc_response(request_id: str, data: Mapping[str, Any]) -> Msg:
    return _msg(ME_RPC_RESPONSE_PREFIX + request_id, dict(data))


def parse_rpc(payload: bytes) -> GwRpc:
    body = _load_object(payload)
    device = body.get("device")
    data = body.get("data")
    if not isinstance(device, str) or not isinstance(data, dict):
        raise ProtocolError("RPC needs 'device' and 'data'")
    rpc_id, method = data.get("id"), data.get("method")
    if not isinstance(rpc_id, int) or not isinstance(method, str):
        raise ProtocolError("RPC data needs integer 'id' and string 'method'")
    params = data.get("params")
    return GwRpc(device, rpc_id, method, {} if params is None else params)


def parse_attr_update(payload: bytes) -> AttrUpdate:
    body = _load_object(payload)
    device, data = body.get("device"), body.get("data")
    if not isinstance(device, str) or not isinstance(data, dict):
        raise ProtocolError("attribute update needs 'device' and 'data'")
    return AttrUpdate(device, data)


def parse_attr_response(payload: bytes) -> AttrResponse:
    body = _load_object(payload)
    req_id, device = body.get("id"), body.get("device")
    if not isinstance(req_id, int) or not isinstance(device, str):
        raise ProtocolError("attribute response needs 'id' and 'device'")
    if isinstance(body.get("values"), dict):
        values = body["values"]
    elif "value" in body:
        values = {"value": body["value"]}
    else:
        values = {}
    return AttrResponse(req_id, device, values)
