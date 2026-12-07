# leaf-edge

Universal firmware runtime for the ESP32-S3, built by [Leaf AI](https://leafai.io).

leaf-edge is a VM/interpreter, not a sensor firmware: it executes generic JSON
programs ("routines" made of primitive ops) sent to it over MQTT, and returns
raw data. **It has no built-in knowledge of any specific sensor or actuator.**
All sensor-specific logic — what a DS18B20's scratchpad bytes mean, how to
calibrate a pH probe, when to run an irrigation routine — lives in the client
that talks to the device, not in the firmware itself.

```
┌──────────────────────────────────────────────────────┐
│  LeafEdge  (Orchestrator)                            │
├────────────────────────┬─────────────────────────────┤
│  ITransport             │  ISetupTransport            │
│  MQTTTransport          │  SerialSetupTransport        │
├────────────────────────┴─────────────────────────────┤
│  CommandHandler · ExecutionEngine                     │
├───────────────────────────────────────────────────────┤
│  IOpDriver  (Hardware Drivers)                        │
│  UART · I2C · SDI-12 · 1-Wire · PWM · DAC · ADC · GPIO│
└───────────────────────────────────────────────────────┘
```

See [`docs/architecture.md`](docs/architecture.md) for the full design (why it's
structured this way, the four abstraction layers, concurrency model) and
[`docs/ops.md`](docs/ops.md) for the complete JSON op reference.

## Reference hardware

leaf-edge runs on any ESP32-S3 board. If you want known-good hardware rather
than wiring your own, Leaf AI designs and sells
[**Leaf Edge Compute S3**](https://github.com/leafai-io/leaf-edge-compute-s3)
— open hardware (schematics, PCB layout, and fabrication files are all
public) with LoRa, local storage, and power management built in.

## The one thing to understand before you start

Reading a sensor with leaf-edge is **two steps that are deliberately kept
separate**:

1. **Protocol** — the firmware talks UART/I2C/SDI-12/1-Wire/GPIO and gives you
   back raw bytes or a raw value. This part is generic and sensor-agnostic.
2. **Decoding** — turning those raw bytes into a real-world value (a
   temperature, a pH, a soil moisture %) is *your* job, expressed declaratively
   in the JSON program via ops like `PARSE_BYTES`, not something the firmware
   does for you. See the walkthrough below for exactly what that looks like.

If you skip straight to wiring up a sensor and wonder why you're getting raw
numbers back instead of a temperature — this is why, and it's intentional
(see [Key Design Principle 1](docs/architecture.md) and the comment at the top
of [`OneWireDriver.h`](src/engine/drivers/OneWireDriver.h)).

## Quickstart

Requires [PlatformIO](https://platformio.org/).

```bash
# build
pio run -e leaf-edge-node-2        # 3-pin RGB status LED
pio run -e leaf-edge-node-3        # WS2812B status LED

# flash + open serial monitor
pio run -e leaf-edge-node-2 -t upload
pio device monitor -b 115200
```

On first boot the device drops into a blocking serial provisioning prompt
(human-readable by default; add `-DSERIAL_SETUP_JSON=1` for the JSON tool
mode used by factory flashing). At minimum it needs a serial number, WiFi,
and an MQTT broker before it will boot into normal operation:

```
setserial MY-DEVICE-001
setwifi MySSID MyPassword
setmqtt broker.example.com 1883 mqttuser mqttpass
done
```

From here, see
[`docs/examples/ds18b20-end-to-end.md`](docs/examples/ds18b20-end-to-end.md)
for a complete walkthrough — wiring a real sensor, sending it a program over
MQTT, and getting a calibrated reading back — or
[`docs/ops.md`](docs/ops.md) for the full op/command reference.

## Docs

- [`docs/architecture.md`](docs/architecture.md) — design, abstraction layers, concurrency
- [`docs/ops.md`](docs/ops.md) — JSON op & command reference
- [`docs/examples/`](docs/examples/) — end-to-end walkthroughs

## Contributing

See [`CONTRIBUTING.md`](CONTRIBUTING.md).

## License

Apache License 2.0 — see [`LICENSE`](LICENSE).
