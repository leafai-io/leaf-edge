# Mycel Studio Integration

[Mycel Studio](https://mycel.studio) provides the configuration, compilation and management environment for leaf-edge.

Device Models describe the hardware and its available interfaces. Sensor and Actuator Profiles define the characteristics, data interpretation and execution logic of connected components. Mycel Studio combines these definitions with the actual device configuration and compiles them into executable JSON programs for the leaf-edge runtime.

The resulting configuration is delivered over MQTT and executed directly on the embedded device. Sensor-specific interpretation, calibration and application logic remain within Mycel Studio, keeping the firmware independent of individual hardware configurations and sensor models.

This separation establishes a consistent workflow from hardware definition and component configuration to embedded execution and processed measurement data.

## Configuration Workflow

The configuration process connects hardware definitions, component profiles and physical device assignments into a single executable configuration.

```text
Device Model
    │
    │  Hardware architecture
    │  Channels, protocols and pin mappings
    ▼
Sensor / Actuator Profile
    │
    │  Metrics, Edge Program, calculations
    │  Protocol operations and component behavior
    ▼
Device Configuration
    │
    │  Physical or virtual device
    │  Channel and protocol assignment
    ▼
Profile Assignment
    │
    │  Compatible profile selected and activated
    ▼
Mycel Studio Compilation
    │
    │  Device + Device Model + Profile
    │  → runtime:configure payload
    ▼
MQTT Configuration Delivery
    │
    ▼
leaf-edge Runtime
    │
    │  Executes protocol operations
    │  Acquires and publishes raw readings
    ▼
Mycel Studio Data Processing
    │
    │  Profile calculations and calibration
    │  Metric labeling and processing
    ▼
Live Measurement Data
```

Device Models and Profiles are reusable definitions. They are created once for a hardware type or component model and can subsequently be assigned to multiple devices.

## 01 · Hardware Definition — Device Models

A Device Model describes the hardware architecture of a board. It defines available channels, supported communication protocols and the pin mappings associated with each interface.

Create a Device Model for the target hardware or reuse an existing definition, such as `leaf-edge-compute-s3`.

### Configuration

1. **Create a Device Model** — Define its name, slug and firmware reference. Add at least one connectivity entry, such as `wifi` or `mqtt`.
2. **Define channels** — Add the available sensor or actuator channels and assign a label to each one (e.g. `S1`).
3. **Configure protocols** — Assign one or more supported protocols to each channel (e.g. `SDI-12`). Each protocol configuration includes its corresponding pin mapping.
4. **Configure bus interfaces** — For multi-drop interfaces such as 1-Wire, enable the **1-Wire multi-drop bus** option to activate bus scanning.

For 1-Wire interfaces, this setting enables `ONEWIRE_SEARCH` functionality in the runtime. It is required when multiple devices share the same bus.

Channels are optional when initially saving a Device Model. However, a Profile can only be assigned to a device channel if the corresponding Device Model provides a compatible channel and protocol.

![alt text](images/Device-Model-Editor.png)

## 02 · Component Definition — Sensor & Actuator Profiles

Profiles describe the behavior and data characteristics of individual sensor and actuator models. They provide the component-specific configuration used by Mycel Studio to generate executable programs for leaf-edge.

### Sensor Profiles

A Sensor Profile defines the measurements provided by a sensor, the embedded operations required to acquire its readings, and the calculations used to convert raw values into meaningful metrics.

#### Configuration

1. **Create a Profile** — Define its name and type.
2. **Define Metrics** — Specify the metric keys representing the sensor's measurement outputs (e.g. `vwc`, `soil_temp`). These keys are referenced by the Edge Program and subsequent calculations.
3. **Configure the Edge Program** — Define the `{routines, schedule}` JSON structure containing the operations executed by leaf-edge. The program is authored directly in the code editor, which provides syntax highlighting and autocomplete.
4. **Define Calculations** — Configure formulas for each output metric. Calculations reference the metric keys defined above and can use named calibration parameters to transform raw readings into calibrated measurements.
5. **Configure Filters** (optional) — Apply rolling-window smoothing to raw measurement data before further processing.
6. **Configure the Decoder** — Only required for LoRaWAN-based devices. For direct WiFi/MQTT configurations, this section is not needed.

The Edge Program uses the operation vocabulary documented in [`docs/ops.md`](ops.md). This reference describes the available runtime operations and their parameters.

![alt text](images/Sensor-Profile-Editor.png)

### Actuator Profiles

Actuator Profiles define the commands and configurable properties exposed by an actuator.

Their structure differs from Sensor Profiles:

- **Commands** — A list of named commands, each containing its own `ops` array defining the operations executed by leaf-edge.
- **Properties** — A list of configuration values used to control actuator behavior.

The Device Model and Profile together determine how these commands are mapped to the hardware interfaces available on the target device.

![alt text](images/Actuator-Profile-Editor.png)

## 03 · Device Configuration — Profile Assignment

Once a Device Model and the corresponding Profiles are available, they can be combined in a physical or virtual device configuration.

The Device Model determines which channels and protocols are available. Mycel Studio uses this information to identify compatible Profiles during assignment.

### Configuration

1. **Select a device** — Open the device configuration in Mycel Studio.
2. **Select a channel** — Choose an available channel defined by the device's Device Model.
3. **Choose a Profile** — Studio displays Profiles compatible with the channel's configured protocols.
4. **Connect the Profile** — Select the desired Profile and confirm the assignment using **Connect**.
5. **Activate the channel** — Enable the channel to activate its configuration.

Once activated, the channel is marked as **Active** and its configuration becomes part of the device's runtime configuration.

The same workflow applies to virtual devices, allowing configurations to be prepared and tested before deployment to physical hardware.

![alt text](images/Assign-Profile.png)

## 04 · Runtime Compilation

When a Profile is assigned and activated, Mycel Studio combines the relevant configuration data into an executable runtime configuration.

The compilation process resolves the following elements:

- **Device configuration** — The target device and its assigned components.
- **Device Model** — Available hardware channels, protocols and pin mappings.
- **Profile** — The Edge Program, component-specific parameters and protocol operations.
- **Channel assignment** — The actual hardware interface and its associated configuration, including bus addresses where applicable.

The result is a `runtime:configure` payload containing the executable JSON structure expected by leaf-edge.

The compiled configuration is available in the channel's **Edge Program** tab. It represents the actual program generated for the assigned component, including the resolved hardware parameters.

### Example: SDI-12 Soil Moisture Sensor

The following example illustrates a compiled runtime configuration for a TEROS 12 soil moisture sensor connected through an SDI-12 interface.

```json
{
  "routines": {
    "measure_teros12": [
      {
        "op": "SDI12_CMD",
        "pin": 5,
        "cmd": "0M!",
        "timeout_ms": 1500,
        "store": "sdi_ack"
      },
      {
        "op": "PARSE_SDI12",
        "source": "sdi_ack",
        "format": "ack"
      },
      {
        "op": "WAIT",
        "ms": 2500
      },
      {
        "op": "SDI12_CMD",
        "pin": 5,
        "cmd": "0D0!",
        "timeout_ms": 1500,
        "store": "sdi_data"
      },
      {
        "op": "PARSE_SDI12",
        "source": "sdi_data",
        "format": "data",
        "fields": [
          {
            "name": "raw_vwc",
            "index": 0,
            "decimals": 3
          },
          {
            "name": "temperature",
            "index": 1,
            "decimals": 2
          },
          {
            "name": "ec_bulk",
            "index": 2,
            "decimals": 3
          }
        ]
      },
      {
        "op": "PUBLISH",
        "field": "raw_vwc",
        "source": "raw_vwc"
      },
      {
        "op": "PUBLISH",
        "field": "temperature",
        "source": "temperature"
      },
      {
        "op": "PUBLISH",
        "field": "ec_bulk",
        "source": "ec_bulk"
      },
      {
        "op": "SEND"
      }
    ]
  },
  "schedule": [
    {
      "routine": "measure_teros12",
      "interval_ms": 60000
    }
  ]
}
```

The example demonstrates how generic runtime operations are combined into a sensor-specific measurement sequence.

`SDI12_CMD` handles communication with the SDI-12 interface, while `PARSE_SDI12` interprets the protocol response and extracts the measurement fields. `PUBLISH` makes the resulting values available for transmission, and `SEND` publishes the collected readings.

These operations are generic and documented in [`docs/ops.md`](ops.md). The runtime does not contain dedicated TEROS 12 logic or sensor-specific decoding code.

Instead, Mycel Studio generates the required sequence from the Device Model, Profile and actual device assignment. Hardware-specific details, such as the pin mapping and bus address, are resolved during compilation.

## 05 · Measurement Processing

After execution, leaf-edge transmits the acquired measurement data through MQTT. Mycel Studio receives these raw readings and processes them using the calculations defined in the assigned Sensor Profile.

For example, the `raw_vwc` measurement from the previous configuration can be passed through a Profile calculation to derive volumetric water content.

This processing layer handles:

- Metric interpretation and labeling
- Unit conversion
- Sensor calibration
- Formula-based calculations
- Optional measurement filtering

The resulting metrics are displayed in Mycel Studio and can be used throughout the platform for monitoring, analysis and automation.

Sensor-specific calculations therefore remain independent of the embedded firmware. Changes to calibration parameters or processing formulas can be managed through the Profile without modifying the underlying runtime operations.

## Profile Sharing

Mycel Studio supports public sharing of Profiles, allowing users to discover and reuse component definitions created by other members of the community.

The public sharing model distinguishes between descriptive Profile information and implementation-specific configuration.

**Shared information:**
- Profile name and descriptive documentation
- Metric definitions

**Private information:**
- Edge Program
- LoRaWAN decoder configuration
- Calculations and calibration logic

This allows Profiles to serve as reusable component references while keeping sensor-specific implementation logic under the control of their authors.

The underlying leaf-edge runtime, its operation vocabulary and the hardware integration architecture remain openly documented and available for further development.