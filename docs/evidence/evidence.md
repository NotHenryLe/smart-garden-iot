# Evidence index

One row per claimed element. Fill "Evidence" with file names in this folder,
log excerpts and the demo-video timestamp as each element is finished.

| Code | Element | Status | Evidence | Video |
|---|---|---|---|---|
| T06 | ESP-NOW | pending | | |
| T07 | On-device web server | pending | | |
| T08 | PC gateway | pending | | |
| T10 | Gateway local UI | pending | | |
| T11 | Dashboard / templates | pending | | |
| T12 | RuleChain automation | pending | | |
| T13 | Threshold alerts (email) | pending | | |
| T14 | OTA update | pending (buffer) | | |
| T15 | CoreIOT gateway sync | pending | | |
| N07 | Self-hosted ThingsBoard | pending | | |

## Bench log (hardware bring-up)

| Date | What | Evidence |
|---|---|---|
| 01/12 | Three YoloUNO boards: ESP32-S3, 16 MB flash, 8 MB PSRAM → Node A uses `default_16MB.csv` (6.25 MB OTA slots) | `bench_2026-12-01_flash_id.log` |
| 01/12 | Node A flashed on board 1; with the DHT20 unplugged the loop stalled 1 s per read and flooded I2C errors; fixed by probing the sensor first | `bench_2026-12-01_node_a_no_dht20.log` |
