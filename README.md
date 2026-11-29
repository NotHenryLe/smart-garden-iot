# Smart Garden IoT

A smart-garden system built for the IoT course project (HCMUT, semester 261):
a YoloUNO (ESP32-S3) garden controller and a Yolo:Bit tank/security node talk
over ESP-NOW; a Python IoT gateway on a PC aggregates their data, forwards it to
the CoreIOT platform through the ThingsBoard Gateway API, and relays dashboard
and rule-chain commands back to the devices.

Status: in development. The full user guide (installation, configuration,
build, flash and run) will be written here; until then see:

- Design: [docs/design/2026-11-29-smart-garden-design.md](docs/design/2026-11-29-smart-garden-design.md)
- Implementation plan: [docs/superpowers/plans/2026-11-29-smart-garden.md](docs/superpowers/plans/2026-11-29-smart-garden.md)

## Repository layout

```
firmware/   PlatformIO project (Node A = YoloUNO, Node B = Yolo:Bit)
gateway/    Python IoT gateway with a local web UI
coreiot/    Provisioning script, rule chain and dashboard exports
infra/      Docker Compose: Mosquitto broker, ThingsBoard CE (self-hosted)
tools/      Simulators and measurement scripts
docs/       Design, plan, evidence, report sources
```
