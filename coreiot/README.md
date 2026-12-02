# CoreIOT / ThingsBoard setup

Everything on the platform side is created by `provision.py`, so CoreIOT and the
self-hosted ThingsBoard (N07, `infra/docker-compose.yml`) end up identical.

## What `provision.py` creates (idempotent: re-running updates, never duplicates)

| Object | Name | Source |
|---|---|---|
| Device profiles | `garden-gateway`, `garden-controller` (alarm: *High temperature*), `garden-tank` (alarms: *Tank low*, *Fire detected*, *Poor air*) | `profiles.py` |
| Rule chain | *Garden automation*, default chain of `garden-controller` and `garden-tank` | `rule_chain.py` → `rule_chains/garden_automation.json` |
| Devices | `SG-Gateway` ("Is gateway"), `SG-NodeA-Controller`, `SG-NodeB-Tank` | `provision.py` |
| Attributes | Node A shared thresholds (`soil_dry` 35, `fan_on_c` 33, `fan_full_c` 35, `light_low` 30, `light_from_h` 6, `light_to_h` 18, `tank_block` 10, ...), gateway `report_interval_s` 10, `inactivityTimeout` 120 s on both nodes | `provision.py` |
| Dashboard | *Smart Garden* | `dashboard.py` → `dashboards/smart_garden.json` |
| Tokens | `<PREFIX>_GATEWAY_TOKEN`, `<PREFIX>_NODE_A_TOKEN` written into `gateway/.env` | — |

## Run it

1. Create `coreiot/.env` (git-ignored) with your **CoreIOT login** (not a device token):

   ```
   TB_URL=https://app.coreiot.io
   TB_USER=<your CoreIOT e-mail>
   TB_PASSWORD=<your CoreIOT password>
   ```

2. Provision and start the gateway against CoreIOT:

   ```
   gateway/.venv/Scripts/python.exe coreiot/provision.py --env-prefix COREIOT
   gateway/.venv/Scripts/python.exe -m smart_gateway --target coreiot
   ```

   For the local ThingsBoard use `--env-prefix LOCAL` with `TB_URL=http://localhost:9090`
   (test tenant `tenant@thingsboard.org` / `tenant`) and `--target local`.

   CoreIOT accounts with **two-factor authentication** (e-mail code): run `provision.py`
   (and `diagnose.py`) in a terminal; it asks for the code CoreIOT e-mails you. Environment
   variables override `coreiot/.env`, so the local commands above still reach localhost.

   `python coreiot/diagnose.py` is read-only: it writes `docs/evidence/coreiot_diagnose.json`
   (profiles and their rule chain, chain nodes, devices with their latest telemetry keys,
   active alarms, rule-node errors) without tokens — use it when something does not react.

3. Notification rule (UI only, T13): see *E-mail alerts* below.

## E-mail alerts (T13)

### The alarm types the system raises

Type the names exactly as below (case and spaces matter) when the rule asks for alarm types.

| Alarm type | Raised on | Condition (cleared when) | Severity | Created by |
|---|---|---|---|---|
| `High temperature` | SG-NodeA-Controller | `temperature` > 35 °C (< 33 °C) | MAJOR | profile `garden-controller` |
| `Tank low` | SG-NodeB-Tank | `tank_pct` < 15 % (≥ 20 %) | CRITICAL | profile `garden-tank` |
| `Fire detected` | SG-NodeB-Tank | `flame` = true (false) | CRITICAL | profile `garden-tank` |
| `Poor air` | SG-NodeB-Tank | `air_ratio` > 1.5 (< 1.3) | WARNING | profile `garden-tank` |
| `Night motion` | SG-NodeB-Tank | `motion` between 22:00 and 05:00 (acknowledge / clear by hand) | WARNING | rule chain *Garden automation* |
| `Node offline` | either node | no data for 120 s (data again) | CRITICAL | rule chain *Garden automation* |

### Create the rule (CoreIOT web UI)

1. **Notification center → Rules → `+` (Add rule)**.
2. **Name**: `Garden alarms`. **Trigger**: `Alarm`.
3. **Recipients**: pick the target `Tenant administrators` (your account), or create a target
   of type *Platform users* → *User list* → your user.
4. **Notification template**: *Create new* → name `Garden alarm e-mail`, delivery methods
   **Web** and **Email**. Suggested texts:
   - Subject: `[Smart Garden] ${alarmSeverity}: ${alarmType}`
   - Message: `${alarmOriginatorName}: ${alarmType} is ${alarmStatus} (severity ${alarmSeverity}).`
5. **Next → alarm trigger settings**:
   - **Alarm types**: the six names of the table, one per entry (Enter after each).
   - **Alarm severities**: leave empty (= all).
   - **Notify on**: `Created`, `Severity changed`, `Cleared`.
6. **Add**. The rule is active right away.

### Check that it works

- **Without waiting:** the real tank reads 0 %, so *Tank low* is always active. Clear it in the
  dashboard's alarm table (✕): the profile raises it again within one report (5 s) → a new
  *Created* alarm → web notification (bell icon) and an e-mail.
- **Real event:** a lighter 15-20 cm from Node B's flame sensor → *Fire detected* (CRITICAL).
- No e-mail but the bell shows the notification → CoreIOT's mail server did not deliver: look in
  Spam; otherwise keep the web/mobile notification as evidence and tell Claude (fallback: a
  rule-chain *send email* node with your own SMTP).

## The Smart Garden dashboard (T11)

Aliases select devices **by device profile** (Node A = `garden-controller`, Node B =
`garden-tank`, Gateway = `garden-gateway`, "Garden nodes" = both), so the same JSON works
on any tenant without device ids — the dashboard is a template.

| Row | Widgets |
|---|---|
| Sensors | Temperature, humidity, soil, light (Node A); water tank (Node B); flame status |
| Controls | Pump 15 s, grow light, AUTO/manual switches; Beep button (Node B); fan and shade sliders |
| History | Node A climate chart; tank, motion and fan chart |
| Automation | Threshold editor (Node A shared attributes, pushed to the board by the gateway): water below, fan 50 % above (33 °C), fan 100 % above (35 °C), grow light below / from / until (30 %, 6-18 h; 0-24 = all day), pump blocked below; alarm table (both nodes, 7 days) |
| System | Nodes online, buffered points, messages up (gateway); ESP-NOW loss; Node A firmware; simulated sensors |

Controls read their state from telemetry (`pump`, `grow_light`, `mode`, `fan`, `shade`,
`flame`) instead of asking the device by RPC, so the dashboard never shows "Request
timeout" when a board is offline. In **AUTO** mode the rule chain overrides the fan and
grow light within one report (10 s); switch to manual to drive them by hand.

To change the dashboard, edit `dashboard.py`, run `python coreiot/dashboard.py`, then
re-run `provision.py` (tests: `pytest coreiot/tests`). `widget_defaults.json` is a snapshot
of the ThingsBoard 4.2.1 widget types the generator starts from; CoreIOT runs 4.3.1.
