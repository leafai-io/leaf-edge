# leaf-edge

**Universal embedded runtime for ESP32-S3.**

leaf-edge is the embedded execution runtime developed by [Leaf AI](https://leafai.io). It provides a hardware abstraction layer and a JSON-based execution environment for sensor and actuator operations.

Rather than implementing individual sensor drivers or application-specific firmware, leaf-edge executes generic programs composed of primitive operations. These programs are compiled and delivered through MQTT, defining how the connected hardware is accessed, how measurements are acquired and how data is transmitted.

**Mycel Studio** provides the configuration and management environment for leaf-edge. Through Device Models and Sensor and Actuator Profiles, hardware configurations, component behavior and measurement logic are defined and compiled into executable runtime programs.

This separation keeps the embedded runtime independent of individual sensor models and applications while providing a consistent way to configure, deploy and manage connected devices.

## Architecture

leaf-edge is built around four abstraction layers, separating communication, command handling, execution and hardware access.

```text
┌──────────────────────────────────────────────────────┐
│  LeafEdge  (Orchestrator)                            │
├────────────────────────┬─────────────────────────────┤
│  ITransport             │  ISetupTransport            │
│  MQTTTransport          │  SerialSetupTransport      │
├────────────────────────┴─────────────────────────────┤
│  CommandHandler · ExecutionEngine                    │
├──────────────────────────────────────────────────────┤
│  IOpDriver  (Hardware Drivers)                        │
│  UART · I2C · SDI-12 · 1-Wire · PWM · DAC · ADC · GPIO│
└──────────────────────────────────────────────────────┘
```

The architecture separates the execution engine from the underlying hardware interfaces. Communication transports, command processing and hardware drivers operate through dedicated abstractions.

See [Architecture](docs/architecture.md) for the complete design, including the four abstraction layers and concurrency model.

See [Operations Reference](docs/ops.md) for the complete JSON operation and command specification.

## Mycel Studio Integration

[Mycel Studio](https://mycel.studio) provides the configuration, compilation and management environment for leaf-edge.

The integration connects hardware definitions, component Profiles and device configurations into executable runtime programs.

- **Device Models** define hardware channels, supported protocols and pin mappings.
- **Sensor Profiles** define measurement metrics, Edge Programs and data interpretation.
- **Actuator Profiles** define commands, operations and configurable properties.
- **Device Configuration** connects Profiles to compatible hardware channels.
- **Runtime Compilation** combines these definitions into the JSON configuration executed by leaf-edge.

Mycel Studio compiles the resulting configuration into a `runtime:configure` payload and delivers it to the device over MQTT.

leaf-edge executes the generic protocol operations defined in that program. Mycel Studio handles the component-specific configuration, calibration and measurement processing.

This architecture allows sensor and actuator configurations to be developed, reused and managed without requiring dedicated firmware implementations for individual components.

See [Mycel Studio Integration](docs/mycel-studio.md) for the complete workflow, from Device Models and Profiles to runtime compilation and measurement processing.

## Reference Hardware

leaf-edge is designed for ESP32-S3-based hardware.

For a reference implementation, Leaf AI develops and maintains the [**Leaf Edge Compute S3**](https://github.com/leafai-io/leaf-edge-compute-s3).

<Insert reference hardware image>

The board is designed as an open hardware platform, with publicly available schematics, PCB layouts and fabrication files. Integrated capabilities include:

- ESP32-S3 processing
- LoRa connectivity
- Local storage
- Power management
- Expandable hardware interfaces

The reference hardware provides a starting point for building and deploying leaf-edge-based systems.

## Getting Started

The recommended workflow is to configure your hardware and connected components through Mycel Studio.

Start by defining or selecting a Device Model, then create or reuse the appropriate Sensor and Actuator Profiles. Assign these Profiles to the corresponding device channels and activate the configuration.

Mycel Studio generates the executable runtime configuration and delivers it to the device over MQTT.

See the [Mycel Studio Integration Guide](docs/mycel-studio.md) for a complete walkthrough.

### Firmware Development

To build and flash leaf-edge directly, the firmware development environment requires [PlatformIO](https://platformio.org/).

**Build**

```bash
pio run -e leaf-edge-node-2
pio run -e leaf-edge-node-3
```

- `leaf-edge-node-2` — 3-pin RGB status LED
- `leaf-edge-node-3` — WS2812B status LED

**Flash and open the serial monitor**

```bash
pio run -e leaf-edge-node-2 -t upload
pio device monitor -b 115200
```

### Initial Provisioning

On first boot, the device enters a serial provisioning interface.

The default mode uses human-readable commands. For factory flashing and automated provisioning, JSON mode can be enabled using `-DSERIAL_SETUP_JSON=1`.

At minimum, the device requires a serial number, WiFi credentials and an MQTT broker configuration.

Example:

```text
setserial MY-DEVICE-001
setwifi MySSID MyPassword
setmqtt broker.example.com 1883 mqttuser mqttpass
done
```

Once provisioning is complete, the device connects to its configured MQTT broker and becomes available for runtime configuration.

### Operation Reference

The runtime executes JSON programs composed of generic operations. These operations provide access to the supported hardware interfaces and define the execution sequences used by configured components.

See [`docs/ops.md`](docs/ops.md) for the complete operation reference, including parameters, execution behavior and examples.

For a complete sensor integration example, see the [DS18B20 end-to-end walkthrough](docs/examples/ds18b20-end-to-end.md).

## Documentation

| Document | Description |
|---|---|
| [Architecture](docs/architecture.md) | System design, abstraction layers and concurrency |
| [Operations Reference](docs/ops.md) | JSON operations and command specification |
| [Mycel Studio Integration](docs/mycel-studio.md) | Device Models, Profiles, compilation and data processing |
| [Examples](docs/examples/) | End-to-end hardware and sensor walkthroughs |

## Contributing

Contributions to the firmware, hardware integrations and documentation are welcome.

See [CONTRIBUTING.md](CONTRIBUTING.md) for contribution guidelines.

## License

Apache License 2.0. See [LICENSE](LICENSE).