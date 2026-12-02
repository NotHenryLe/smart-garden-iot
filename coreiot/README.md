# CoreIOT / ThingsBoard setup

Everything on the platform side is created by `provision.py`, so CoreIOT and the
self-hosted ThingsBoard (N07, `infra/docker-compose.yml`) end up identical.

## What `provision.py` creates (idempotent: re-running updates, never duplicates)

| Object | Name | Source |
|---|---|---|
| Device profiles | `garden-gateway`, `garden-controller` (alarm: *High temperature*), `garden-tank` (alarms: *Tank low*, *Fire detected*, *Poor air*) | `profiles.py` |
| Rule chain | *Garden automation*, default chain of `garden-controller` and `garden-tank` | `rule_chain.py` → `rule_chains/garden_automation.json` |
| Devices | `SG-Gateway` ("Is gateway"), `SG-NodeA-Controller`, `SG-NodeB-Tank` | `provision.py` |
| Attributes | Node A shared thresholds (`soil_dry` 35, `fan_on_c` 30, `light_low` 30, `tank_block` 10, ...), gateway `report_interval_s` 10, `inactivityTimeout` 120 s on both nodes | `provision.py` |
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

3. Notification rule (UI only): *Notification center → Rules → Add*: trigger **Alarm**,
   alarm types *High temperature, Tank low, Fire detected, Poor air, Night motion,
   Node offline*, delivery **Email** to yourself (T13).

## The Smart Garden dashboard (T11)

Aliases select devices **by device profile** (Node A = `garden-controller`, Node B =
`garden-tank`, Gateway = `garden-gateway`, "Garden nodes" = both), so the same JSON works
on any tenant without device ids — the dashboard is a template.

| Row | Widgets |
|---|---|
| Sensors | Temperature, humidity, soil, light (Node A); water tank (Node B); flame status |
| Controls | Pump 15 s, grow light, AUTO/manual switches; Beep button (Node B); fan and shade sliders |
| History | Node A climate chart; tank, motion and fan chart |
| Automation | Threshold editor (Node A shared attributes, pushed to the board by the gateway); alarm table (both nodes, 7 days) |
| System | Nodes online, buffered points, messages up (gateway); ESP-NOW loss; Node A firmware; simulated sensors |

Controls read their state from telemetry (`pump`, `grow_light`, `mode`, `fan`, `shade`,
`flame`) instead of asking the device by RPC, so the dashboard never shows "Request
timeout" when a board is offline. In **AUTO** mode the rule chain overrides the fan and
grow light within one report (10 s); switch to manual to drive them by hand.

To change the dashboard, edit `dashboard.py`, run `python coreiot/dashboard.py`, then
re-run `provision.py` (tests: `pytest coreiot/tests`). `widget_defaults.json` is a snapshot
of the ThingsBoard 4.2.1 widget types the generator starts from; CoreIOT runs 4.3.1.
