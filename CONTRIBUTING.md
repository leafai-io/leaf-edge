# Contributing to leaf-edge

## Before you open a PR

Read [`docs/architecture.md`](docs/architecture.md) first. Every part of this
firmware follows the same pattern — interface + registry + concrete module
(`ITransport`, `ISetupTransport`, `ISetupModule`, `IOpDriver`) — and the doc
explains which stack a change belongs to and why. Most additions (a new
`IOpDriver` for a protocol, a new `ISetupModule`, a new `ITransport`) are a
new file plus one registration line, with no changes to the existing
registries or orchestrator.

## What belongs here, and what doesn't

leaf-edge is deliberately **sensor-blind**: it knows protocols (UART, I2C,
SDI-12, 1-Wire, GPIO, ...), never specific sensors or actuators. PRs that add
hardcoded knowledge of a particular sensor model, decode a specific
sensor's raw bytes inside a driver, or add business/automation logic do not
belong in this repo — that logic lives in the client/cloud that talks to the
device (see `docs/examples/` for what that split looks like in practice).

PRs that **do** fit: a new protocol driver, a new transport, bug fixes,
timing/concurrency fixes, documentation, examples.

## Building

Requires [PlatformIO](https://platformio.org/).

```bash
pio run -e leaf-edge-node-2   # or leaf-edge-node-3
```

There is no hardware-in-the-loop test suite yet — manual verification against
real hardware is currently the only check beyond compilation. If your change
touches timing-sensitive code (anything running on `EngineTask`, bus drivers),
say in the PR description how you tested it.

## PRs

- Keep PRs focused — one driver/fix/feature per PR.
- Follow the existing code style in the files you're touching (no linter is
  enforced yet).
- If you're adding a new op, driver, or command, update `docs/ops.md` and/or
  `docs/architecture.md` in the same PR.

## Reporting issues

Open a GitHub issue. Include the firmware version (`FIRMWARE_VERSION` in
`config.h`), the board variant (`node-2`/`node-3`), and — if it's a protocol
issue — the exact JSON program you sent.
