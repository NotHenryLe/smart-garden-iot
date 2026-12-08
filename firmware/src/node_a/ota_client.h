// Firmware update over the air (T14), gateway-mediated:
//   CoreIOT OTA package -> gateway downloads and verifies it -> garden/node-a/ota
//   {"url":"http://<pc>:8080/fw/<file>.bin","version":"1.2.0","md5":"..."}
//   -> Node A downloads it with HTTPUpdate (MD5 checked) -> reboots on the new slot.
// Node A reports UPDATING / FAILED on garden/node-a/fw_state; the gateway reports
// UPDATED when the status after the reboot carries the new version.
#pragma once

#include <stddef.h>

// From the MQTT callback: validates and stores the order (no blocking work there).
void ota_request(const char* json, size_t len);

// From loop(): runs a stored order. Blocks for the download (about 10-30 s), then
// restarts on success or reports FAILED and returns.
void ota_poll();
