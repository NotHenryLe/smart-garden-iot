"""MQTT connections (local broker and cloud) built on paho-mqtt 2.x."""

from __future__ import annotations

import logging
from collections.abc import Callable

import paho.mqtt.client as mqtt

log = logging.getLogger(__name__)


class MqttLink:
    """One MQTT connection with automatic reconnect and resubscribe."""

    def __init__(
        self,
        name: str,
        host: str,
        port: int,
        client_id: str,
        username: str | None,
        subscriptions: list[str],
        on_message: Callable[[str, bytes], None],
        on_connect: Callable[[], None] | None = None,
        on_disconnect: Callable[[], None] | None = None,
    ) -> None:
        self.name = name
        self._host, self._port = host, port
        self._subscriptions = subscriptions
        self._on_message = on_message
        self._on_connect = on_connect
        self._on_disconnect = on_disconnect
        self.connected = False
        self._client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=client_id)
        if username:
            self._client.username_pw_set(username)
        self._client.reconnect_delay_set(1, 30)
        self._client.on_connect = self._handle_connect
        self._client.on_disconnect = self._handle_disconnect
        self._client.on_message = self._handle_message

    def _handle_connect(self, client, userdata, flags, reason_code, properties) -> None:
        if reason_code.is_failure:
            log.warning("%s: connection refused: %s", self.name, reason_code)
            return
        for topic in self._subscriptions:
            client.subscribe(topic, qos=1)
        self.connected = True
        log.info("%s: connected to %s:%s", self.name, self._host, self._port)
        if self._on_connect:
            self._on_connect()

    def _handle_disconnect(self, client, userdata, flags, reason_code, properties) -> None:
        was_connected, self.connected = self.connected, False
        if was_connected:
            log.warning("%s: disconnected (%s), reconnecting", self.name, reason_code)
        if self._on_disconnect:
            self._on_disconnect()

    def _handle_message(self, client, userdata, msg: mqtt.MQTTMessage) -> None:
        try:
            self._on_message(msg.topic, msg.payload)
        except Exception:  # keep the network loop alive whatever a handler does
            log.exception("%s: error handling %s", self.name, msg.topic)

    def start(self) -> None:
        self._client.connect_async(self._host, self._port, keepalive=30)
        self._client.loop_start()

    def stop(self) -> None:
        self._client.disconnect()
        self._client.loop_stop()

    def publish(self, topic: str, payload: bytes, qos: int = 1, retain: bool = False) -> bool:
        if not self.connected:
            return False
        info = self._client.publish(topic, payload, qos=qos, retain=retain)
        return info.rc == mqtt.MQTT_ERR_SUCCESS
