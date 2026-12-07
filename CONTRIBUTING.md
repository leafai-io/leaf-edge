# Contributing to leaf-edge

## Before you open a PR

Read [`docs/architecture.md`](docs/architecture.md) first. Every part of this firmware follows the same pattern — interface + registry + concrete module (`ITransport`, `ISetupTransport`, `ISetupModule`, `IOpDriver`) — and the documentation explains which stack a change belongs to and why.

Most additions (a new `IOpDriver` for a protocol, a new `ISetupModule`, or a new `ITransport`) require only a new implementation and one registration line, without modifying existing registries or orchestrators.

## What belongs here, and what doesn't

leaf-edge is deliberately **sensor-blind**: it knows hardware interfaces and protocols (UART, I2C, SDI-12, 1-Wire, GPIO, etc.), never specific sensors or actuators.

PRs that add hardcoded knowledge of a particular sensor model, decode sensor-specific raw data inside a driver, or introduce application-specific business or automation logic do not belong in this repository. That logic is defined and managed in Mycel Studio.

PRs that **do** fit: new protocol drivers, new transports, bug fixes, timing and concurrency improvements, documentation, and examples.

## Building

Requires [PlatformIO](https://platformio.org/).

```bash
pio run -e leaf-edge-node-2   # or leaf-edge-node-3
```

There is no hardware-in-the-loop test suite yet. Manual verification against real hardware is currently the only check beyond compilation.

If your change affects timing-sensitive code (particularly `EngineTask` or bus drivers), describe how you tested it in your PR.

## PRs

- Keep PRs focused — one driver, fix, or feature per PR.
- Follow the existing code style in the files you're touching. No linter is enforced yet.
- If you're adding a new operation, driver, or command, update `docs/ops.md` and/or `docs/architecture.md` in the same PR.

## Reporting issues

Open a GitHub issue. Include the firmware version (`FIRMWARE_VERSION` in `config.h`), the board variant (`node-2` or `node-3`), and — if it's a protocol issue — the exact JSON program you sent.