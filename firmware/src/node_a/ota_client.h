// Firmware update over the air (T14), gateway-mediated:
//   CoreIOT OTA package -> gateway downloads and verifies it -> garden/node-a/ota
//   {"url":"http://<pc>:8080/fw/<file>.bin","version":"1.2.0","md5":"..."}
//   -> Node A downloads it with HTTPUpdate (MD5 checked) -> reboots on the new slot.
// Node A reports UPDATING / FAILED on garden/node-a/fw_state; the gateway reports
// UPDATED when the status after the reboot carries the new version.
// The new image boots on probation (ESP-IDF app rollback): it is kept once Node A
// connects to the gateway's broker, otherwise the previous image is restored.
#pragma once

#include <stddef.h>
#include <stdint.h>

// From setup(): notes whether this boot is the first one of a new, unconfirmed image.
void ota_begin();

// From the MQTT callback: validates and stores the order (no blocking work there).
void ota_request(const char* json, size_t len);

// From loop(): confirms or rolls back an image on probation, and runs a stored order.
// An order blocks for the download (about 10 s), then restarts on success or reports
// FAILED and returns.
void ota_poll(uint32_t now_ms);
