# leaf-edge — Architecture

## Overview

leaf-edge is a universal firmware runtime for ESP32-S3. It acts as a VM/interpreter: all sensor-specific logic, calibration, unit conversion, and application logic is defined and managed in Mycel Studio. The firmware executes generic JSON programs compiled and deployed by Mycel Studio, interacts with hardware through generic drivers, and returns raw data for processing in Mycel Studio.

The firmware has no built-in knowledge of specific sensors or actuators. Hardware access is handled through generic operations, while sensor and actuator definitions, interpretation, and application logic remain configurable in Mycel Studio.


```
┌──────────────────────────────────────────────────────┐
│  LeafEdge  (Orchestrator)                            │
├────────────────────────┬─────────────────────────────┤
│  ITransport            │  ISetupTransport             │
│  MQTTTransport         │  SerialSetupTransport        │
│  LoRaTransport (future)│  BLESetupTransport (future)  │
│                        │  + ISetupModule registry     │
│                        │    WiFiSetupModule           │
│                        │    MQTTSetupModule           │
├────────────────────────┴─────────────────────────────┤
│  System Services                                      │
│  WiFiManager · TaskManager · RuntimeConfig           │
│  ProgramStore · Logger                               │
├───────────────────────────────────────────────────────┤
│  CommandHandler  (Pure Router)                       │
│  + Command Modules                                   │
│    SystemModule  (system:info, system:reboot)        │
│    RuntimeModule (runtime:configure/exec/status/clear│
├───────────────────────────────────────────────────────┤
│  ExecutionEngine  (Logic Orchestrator)               │
├───────────────────────────────────────────────────────┤
│  IOpDriver  (Hardware Drivers)                       │
│  UART · I2C · SDI12 · PWM · DAC · ADC · GPIO        │
└───────────────────────────────────────────────────────┘
```

Three parallel abstraction stacks — all follow the same pattern (interface + registry + modules):

| Stack | Interface | Registry | Concrete |
|---|---|---|---|
| Operational transport | `ITransport` | LeafEdge holds `ITransport*` | `MQTTTransport` |
| Provisioning channel | `ISetupTransport` | LeafEdge holds `ISetupTransport*` | `SerialSetupTransport` |
| Provisioning commands | `ISetupModule` | `SetupHandler` registry | `WiFiSetupModule`, `MQTTSetupModule` |
| MQTT commands | *(none — concrete modules)* | `CommandHandler` registry | `SystemModule`, `RuntimeModule` |
| Hardware ops | `IOpDriver` | `ExecutionEngine` registry | `UARTDriver`, `I2CDriver`, … |

---

## Concurrency Architecture

The diagram and module descriptions above describe *what* each piece does;
they say nothing about *which thread* runs it. As of the FreeRTOS migration,
the firmware is **not** a single cooperative loop — it runs on four
independent FreeRTOS tasks, each owning one physical/logical resource
exclusively, communicating via queues instead of shared state:

| Task | Core | Owns exclusively |
|---|---|---|
| **NetTask** | 0 | `WiFiManager`, `MQTTTransport` |
| **OtaTask** | 0 (priority 2 — one above the rest) | `OTAModule` |
| **EngineTask** | 1 | `ExecutionEngine`, all `IOpDriver`s (incl. the shared I2C bus), `ProgramStore`, scheduled routines |
| **LedTask** | 1 | `StatusIndicator`, the LED driver hardware |

The Arduino `loop()` task itself only polls `SerialCommandHandler` now —
everything else moved to one of the four tasks above.

**What this means for the module descriptions below:** `TaskManager`
(mentioned throughout as *the* scheduler) is no longer a single shared
instance — NetTask and EngineTask each hold their own private
`TaskManager` (`netTaskMgr_` for heartbeat/wifi_watchdog/link_status,
`engineTaskMgr_` for scheduled `routine:*` tasks). MQTT command dispatch
(`CommandHandler::processMessage`) always runs on NetTask, but
`RuntimeModule` (touches `ExecutionEngine`/`ProgramStore`) and `OTAModule`
hand their work off to EngineTask/OtaTask respectively via a
`setDispatcher()` job-queue hook instead of running it inline — see those
modules' sections below.

---

## Layers

### LeafEdge — Orchestrator (`src/LeafEdge.h/.cpp`)

The top-level class. Owns and wires all subsystems together. It is the only place that knows about concrete implementations — everything below it works through interfaces.

**Responsibilities:**
- Boot sequence and system init
- Registering `ISetupModule` instances in `SetupHandler`
- Creating the four FreeRTOS tasks (Led/Net/Ota/Engine — see Concurrency
  Architecture above) and their queues
- WiFi + transport connection and watchdog (runs on NetTask after boot)
- NTP time sync
- Loading programs from NVS and registering routines in `engineTaskMgr_`
  (EngineTask's private `TaskManager`)
- Registering hardware drivers with `ExecutionEngine`
- Injecting callbacks (publish, response, dispatch) into subsystems

**Note:** `WiFiManager` currently lives in `LeafEdge` rather than inside `MQTTTransport`. This is a known structural item — for a CAN or LoRa build the WiFi watchdog code in `LeafEdge` becomes dead weight. Future work: move `WiFiManager` into `MQTTTransport` so `LeafEdge` is truly transport-blind.

---

### IPlatform — Chip Abstraction (`src/platform/IPlatform.h`)

All chip-specific system calls live here and nowhere else. No module, driver, or service calls `ESP.*`, `rp2040.*`, or any MCU-specific API directly.

```
IPlatform
  ├── ESP32Platform   — ESP32-S3 (current)
  └── RP2350Platform  — Raspberry Pi RP2350 (future)
```

**Interface contract:**
```cpp
class IPlatform {
public:
    virtual void   restart()           = 0;  // SetupHandler, CommandHandler
    virtual size_t freeHeap()    const = 0;  // LeafEdge heartbeat, CommandHandler
    virtual void   deepSleep(uint64_t ms) = 0;  // PowerDriver (planned)
};
```

**Injected into:**

| Consumer | Uses |
|---|---|
| `SetupHandler` | `restart()` after provisioning "done" |
| `SystemModule` | `restart()` for `system:reboot`, `freeHeap()` for `system:info` |
| `LeafEdge` | `freeHeap()` for heartbeat |
| `PowerDriver` *(planned)* | `deepSleep()` for `DEEP_SLEEP` op |

`LeafEdge::initialize()` creates the concrete platform first, then injects it via `setPlatform()` into all consumers. Swapping to RP2350 means creating `RP2350Platform` instead — zero other changes.

---

### ITransport — Operational Transport (`src/network/ITransport.h`)

Abstracts the runtime communication channel. `LeafEdge` only talks to `ITransport*` — the underlying protocol is irrelevant to the rest of the system.

```
ITransport
  ├── MQTTTransport    — WiFi + MQTT broker (current)
  ├── LoRaTransport    — RFM95/SX127x for battery/field devices (future)
  ├── BLETransport     — Bluetooth LE for local/offline (future)
  └── CANTransport     — CAN bus for multi-node setups (future)
```

**Interface contract:**
```cpp
class ITransport {
public:
    virtual bool connect()                                           = 0;
    virtual void disconnect()                                        = 0;
    virtual bool isConnected()                                 const = 0;
    virtual void update()                                            = 0;
    virtual bool publish(const String& topic, const String& payload) = 0;
    virtual void setupDeviceChannel(const String& deviceId)          = 0;
};
```

`setupDeviceChannel()` is called after connect — for MQTT it subscribes to the command topic; for LoRa it sets the device address; for CAN it registers the node ID.

---

### ISetupTransport — Provisioning Channel (`src/setup/ISetupTransport.h`)

Abstracts the channel used to configure a device before it enters normal operation. Runs in a **blocking loop** — the device must not boot normally until provisioning is complete.

```
ISetupTransport
  ├── SerialSetupTransport  — USB serial, human or JSON tool mode (current)
  ├── BLESetupTransport     — BLE characteristic, mobile app (future)
  └── WebPortalSetupTransport — local HTTP AP + HTML form (future)
```

**Key property:** The transport has **no command knowledge**. It only reads bytes/packets, dispatches to `SetupHandler`, and writes responses. Adding a new provisioning command requires zero changes to any transport.

---

### ISetupModule — Provisioning Commands (`src/setup/ISetupModule.h`)

The extension point for provisioning logic. Each module brings its own commands, validation, and info contribution. Registered in `SetupHandler` — not hardcoded anywhere.

```
ISetupModule
  ├── WiFiSetupModule      — "setwifi"      → stores SSID + password to NVS
  ├── MQTTSetupModule      — "setmqtt"      → stores broker/port/user/pass to NVS
  ├── HardwareSetupModule  — "sethardware"  → stores system GPIO pin map to NVS (optional, isRequired = false)
  ├── CANSetupModule       — (optional, future, if CAN needs config)
  └── LoRaSetupModule      — "setlora"      → stores frequency/SF/BW to NVS (future)
```

`HardwareSetupModule` accepts key=value pairs (text mode) or a JSON pins object. It validates that all values are non-negative integers and calls `RuntimeConfig::setSystemPins()`. Not required — if omitted, the device has no system GPIO map until Leaf AI pushes one via `system:configure` over MQTT.

**Interface contract:**
```cpp
class ISetupModule {
public:
    virtual bool        canHandle  (const char* cmd)                    const = 0;
    virtual SetupResult handleJSON (const char* cmd, JsonObjectConst p)       = 0;
    virtual SetupResult handleText (const char* cmd, const String& args)      = 0;
    virtual bool        isRequired ()                                   const = 0;
    virtual bool        isConfigured()                                  const = 0;
    virtual const char* helpText   ()                                   const = 0;
    virtual String      infoKey    ()                                   const = 0;
    virtual String      infoValue  ()                                   const = 0;
};
```

**Not every transport needs a setup module.** A CAN transport with a fixed baud rate in `board.h` needs no provisioning → no `CANSetupModule`. The module is a consequence of needing external credentials, not a requirement.

---

### SetupHandler — Provisioning Dispatcher (`src/setup/SetupHandler.h/.cpp`)

Pure dispatcher — no command logic. Mirrors `ExecutionEngine` for the setup domain.

```cpp
// In LeafEdge::initialize():
setupHandler_.registerModule(new WiFiSetupModule(&config_, &logger_));
setupHandler_.registerModule(new MQTTSetupModule(&config_, &logger_));
```

For a CAN-only build: omit `WiFiSetupModule` and `MQTTSetupModule`, add `CANSetupModule` (if needed). `SerialSetupTransport` and `SetupHandler` are untouched.

`handleDone()` iterates all registered modules and blocks completion if any required module is not yet configured. Calling `reboot()` is the transport's responsibility — after the response is sent, before the restart, so BLE/HTTP can flush their buffer.

---

### CommandHandler — Pure Router (`src/core/CommandHandler.h/.cpp`)

Parses incoming MQTT messages and dispatches to registered command handlers. Contains zero domain logic — all business logic lives in command modules.

```
{ "target": "runtime", "command": "exec", "parameters": {...} }
         │
         ▼
CommandHandler.processMessage()
         │
         ▼  registry lookup: "runtime:exec"
         │
         ▼
RuntimeModule.handleExec(doc, respondFn)
```

Each registered handler receives the full JSON document and a `RespondFn` callback. The handler calls `respond(result)` when it is ready to reply — or does not call it at all (e.g. `runtime:exec` on success, where the SEND op in the op sequence handles the response).

---

### Command Modules (`src/commands/`)

The extension point for MQTT commands. Each module owns its handlers and registers them with `CommandHandler` via `registerWith()`. Adding a new command group requires a new module and one `registerWith()` call in `LeafEdge` — no changes to `CommandHandler`.

**SystemModule** — `system:info`, `system:reboot`, `system:configure`

Depends on `IPlatform` and `RuntimeConfig`. Administrative commands that do not touch the execution engine.

| Command | Action |
|---|---|
| `system:info` | Returns firmware version, device type, uptime, free heap |
| `system:reboot` | Reboots the device via `IPlatform::restart()` |
| `system:configure` | Writes `parameters.pins` into NVS via `RuntimeConfig::setSystemPins()` + `save()`. Used by Mycel Studio to push `DeviceModel.systemPins` to the device over MQTT. |


**OTAModule** — `system:update` *(corrected — previously documented here as `ota:update`, which was never the actual registered command)*

Depends on `IPlatform` and `Logger` (injected via setters). Triggers an HTTP OTA update via a local `HTTPUpdate` instance (20s timeout — the global `httpUpdate` singleton's hardcoded 8s default proved too tight once NetTask started polling MQTT concurrently on the same core, see the migration plan's Phase 2c). Sends one immediate `respond()` ACK ("Update starting") before the blocking download begins; all further communication is via side-effect callbacks set by `LeafEdge`:

| Callback | Fires when | LeafEdge action |
|---|---|---|
| `onUpdateStarted` | Download begins | Set `SystemStatus::OTA_UPDATING`, `LEDStatus::OTA_UPDATING` |
| `onProgress(pct)` | Every 10% of download | Publish `{"progress": pct}` to `/ota` topic (LedTask animates independently — no manual pump needed) |
| `onError(msg)` | `HTTP_UPDATE_FAILED` | Set `SystemStatus::ERROR`, `LEDStatus::ERROR`, publish `{"error": msg}` to `/ota` topic |

This callback pattern decouples transport and LED concerns from the module itself — `OTAModule` has no knowledge of `ITransport` or `IStatusLed`.

**Runs on its own `OtaTask`, not wherever `system:update` was dispatched from** (NetTask). `OTAModule::setDispatcher()` receives a job-posting hook from `LeafEdge`; the `CommandHandler`-registered handler extracts the URL and hands it off instead of calling `handleUpdate()` inline — otherwise the blocking download would have stalled NetTask's own MQTT keepalive and publish-queue draining (this is exactly what happened before the OtaTask split; see the migration plan's Phase 2b). `OTAModule::isUpdateInProgress()` (atomic) lets NetTask's `wifi_watchdog` and `evaluateLinkStatus()` avoid touching WiFi/the LED while a download is in flight.

**RuntimeModule** — `runtime:configure`, `runtime:exec`, `runtime:status`, `runtime:clear`

Depends on `ExecutionEngine` and `ProgramStore` — both EngineTask-exclusive. Fires two callbacks instead of directly manipulating a scheduler — keeping the scheduling concern in `LeafEdge`:

| Callback | Fires when | LeafEdge action |
|---|---|---|
| `onProgramLoaded` | `configure` succeeds | clear + re-register scheduled tasks in `engineTaskMgr_` |
| `onProgramCleared` | `clear` is called | clear scheduled tasks in `engineTaskMgr_` |

`runtime:exec` is the only command that does **not** call `respond` on success. The SEND op in the op sequence publishes the response at the precise moment execution completes. On failure, `respond` is called with the error so mycel is always notified.

**Runs on EngineTask, not wherever the MQTT message was dispatched from**
(NetTask). Like `OTAModule`, `RuntimeModule` gets a `setDispatcher()` hook
from `LeafEdge`: each registered handler re-serializes the incoming
`JsonDocument` to a `String`, hands it off as a job, and re-parses it on
EngineTask before calling the real `handleConfigure`/`handleExec`/etc. —
avoiding the need to reason about `JsonDocument`'s own copy semantics
across a task boundary.

---

### ExecutionEngine — Logic Orchestrator (`src/engine/ExecutionEngine.h/.cpp`)

The engine is a **pure orchestrator**. It loads JSON programs, manages the driver registry, and dispatches ops. It contains no hardware knowledge.

**Logic ops handled internally** (pure computation, no hardware):

| Op | Description |
|---|---|
| `WAIT` | Delay milliseconds |
| `IF` | Conditional branch (`lt`, `gt`, `lte`, `gte`, `eq`, `ne`) |
| `PUBLISH` | Collect a field into the pending send buffer |
| `SEND` | Flush collected fields as a single MQTT message |
| `PARSE_BYTES` | Parse a hex byte string into named float fields |
| `PARSE_SDI12` | Parse an SDI-12 `ack` or `data` response into named fields |

**Key types:**
- `ExecContext` (`src/engine/ExecContext.h`) — named variable store for one routine run
- `ScheduleEntry` — describes when a routine fires (interval or NTP time)

---

### IOpDriver — Hardware Drivers (`src/engine/IOpDriver.h`)

The extension point for all hardware protocols. Each driver owns its hardware state and declares which op names it handles.

```cpp
class IOpDriver {
public:
    virtual bool canHandle(const char* opName) const = 0;
    virtual bool execute(JsonObjectConst op, ExecContext& ctx) = 0;
};
```

**Registered drivers** (in `LeafEdge::initialize()`):

| Driver | File | Ops |
|---|---|---|
| `UARTDriver` | `drivers/UARTDriver` | `UART_WRITE`, `UART_READ`, `UART_POLL` |
| `I2CDriver` | `drivers/I2CDriver` | `I2C_WRITE`, `I2C_READ` |
| `SDI12Driver` | `drivers/SDI12Driver` | `SDI12_CMD` |
| `PWMDriver` | `drivers/PWMDriver` | `PWM_WRITE` |
| `DACDriver` | `drivers/DACDriver` | `DAC_WRITE` |
| `ADCDriver` | `drivers/ADCDriver` | `READ_ADC` |
| `GPIODriver` | `drivers/GPIODriver` | `SET_PIN` |
| `PulseCounterDriver` | `drivers/PulseCounterDriver` | `READ_PULSE_COUNT` |
| `OneWireDriver` | `drivers/OneWireDriver` | `ONEWIRE_READ`, `ONEWIRE_SEARCH` |
| `WS2812Driver` *(LED_TYPE_WS2812B)* | `drivers/WS2812Driver` | `WS2812_WRITE`, `WS2812_CLEAR` |
| `RGBDriver` *(LED_TYPE_RGB)* | `drivers/RGBDriver` | `RGB_WRITE`, `RGB_CLEAR` |
| `PowerDriver` | `drivers/PowerDriver` | `READ_POWER`, `DEEP_SLEEP`, `LIGHT_SLEEP` *(planned)* |

**Status LED (`IStatusLed`):** `WS2812Driver` and `RGBDriver` both implement `IOpDriver` (execution engine) and `IStatusLed` (autonomous status feedback). `LeafEdge` holds `IStatusLed* statusLed_` for direct color control without going through the engine. The concrete type is selected at compile time via build flags — see LED Variants below.

`LEDStatus` (`src/EdgeTypes.h`) — corrected to match the actual enum, which
previously didn't line up with this table (`ONLINE`/`RECONNECTING` never
existed):

| `LEDStatus` | When | Visual |
|---|---|---|
| `BOOTING` | Startup, before WiFi | Dim blue |
| `WIFI_CONNECTING` | WiFi/MQTT connecting or reconnecting | Orange pulse |
| `WIFI_CONNECTED` | *(defined, not currently set anywhere)* | — |
| `RUNNING` | Connected and idle — steady state; a running user program can freely drive the LED via `WS2812_WRITE`/`RGB_WRITE` without being clobbered | Off (LedTask writes it once, then stops touching it) |
| `NO_PROGRAM` | *(defined, not currently set anywhere)* | — |
| `OTA_UPDATING` | OTA download in progress | Cyan pulse, animated independently by LedTask regardless of what NetTask/OtaTask/EngineTask are doing |
| `ERROR` | Missing WiFi credentials, or OTA failed | Red |

A single green "breath" (`ledBreatheOnce()`) also fires once on successful
transport connect, independent of the base status above.

---

## How to add a new Command Module

Adding a new group of MQTT commands requires **two new files** and **two lines** in `LeafEdge`.

### 1. Create the module

`src/commands/DiagnosticsModule.h/.cpp`:

```cpp
class DiagnosticsModule {
public:
    void registerWith(CommandHandler& handler);
private:
    void handlePing(const JsonDocument& doc, RespondFn respond);
};
```

```cpp
void DiagnosticsModule::registerWith(CommandHandler& handler) {
    handler.registerCommand("diagnostics", "ping", [this](const JsonDocument& doc, RespondFn respond) {
        handlePing(doc, respond);
    });
}

void DiagnosticsModule::handlePing(const JsonDocument& doc, RespondFn respond) {
    respond(CommandResult(true, "pong"));
}
```

### 2. Wire in LeafEdge

```cpp
// LeafEdge.h — add member:
DiagnosticsModule diagnosticsModule_;

// LeafEdge.cpp — register:
diagnosticsModule_.registerWith(cmdHandler_);
```

No changes to `CommandHandler`, `SystemModule`, `RuntimeModule`, or the engine.

**Modules with side-effect callbacks:** If a module must trigger LED changes or publish MQTT messages on events (rather than calling `respond()` directly), use the setter-callback pattern. See `OTAModule` (`src/commands/OTAModule.h`) as the reference implementation — dependencies via `setPlatform()`/`setLogger()`, side effects via `setOnUpdateStarted()`/`setOnProgress()`/`setOnError()`.

---

## How to add a new Hardware Driver

Adding a new protocol requires touching **three files** (plus `platformio.ini` if it
needs a library). `OneWireDriver` (`ONEWIRE_READ`, DS18B20) was added exactly this way —
use it as the reference.

### 1. Create the driver

`src/engine/drivers/OneWireDriver.h/.cpp` implementing `IOpDriver`:
```cpp
bool OneWireDriver::canHandle(const char* opName) const {
    return strcmp(opName, "ONEWIRE_READ") == 0;
}
bool OneWireDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    // talk to the hardware, then store the RAW value as a string —
    // no unit conversion, no sensor-specific decoding (Key Design Principle 1)
    ctx.set(String(op["store"] | "result"), rawHexString);
    return true;
}
```

### 2. Register in LeafEdge

```cpp
#include "engine/drivers/OneWireDriver.h"
engine_.registerDriver(new OneWireDriver());
```

### 3. Add the library (only if the driver needs one)

`platformio.ini`, `[base] lib_deps` — shared by every build env:
```ini
lib_deps =
    ...
    paulstoffregen/OneWire@^2.3.7
```

### Done

No changes to `ExecutionEngine`. The new op is immediately available in any `runtime:configure` program:
```json
{ "op": "ONEWIRE_READ", "pin": 5, "store": "raw" }
```

---

## How to add a new Transport

### 1. Create the transport

`src/network/LoRaTransport.h/.cpp` implementing `ITransport`:
```cpp
class LoRaTransport : public ITransport {
public:
    void configure(long frequency, int spreadingFactor, long bandwidth);
    bool connect()    override;
    bool publish(const String& topic, const String& payload) override;
    void setupDeviceChannel(const String& deviceId) override;
    // ...
};
```

### 2. Add a setup module (only if credentials are needed)

`src/setup/modules/LoRaSetupModule.h/.cpp` implementing `ISetupModule`:
```cpp
bool LoRaSetupModule::canHandle(const char* cmd) const {
    return strcmp(cmd, "setlora") == 0;
}
```

### 3. Wire in LeafEdge

```cpp
// LeafEdge.cpp — swap transport + register module:
auto* lora = new LoRaTransport();
lora->configure(868E6, 9, 125000);
transport_ = lora;

setupHandler_.registerModule(new LoRaSetupModule(&config_, &logger_));
```

No changes to `SetupHandler`, `SerialSetupTransport`, `ExecutionEngine`, or any driver.

---

## How to add a new Setup Transport

A new provisioning channel (BLE, web portal, etc.) requires **one new file** and **one line change** in `LeafEdge`.

### 1. Create the transport

`src/setup/BLESetupTransport.h/.cpp` implementing `ISetupTransport`:
```cpp
class BLESetupTransport : public ISetupTransport {
public:
    explicit BLESetupTransport(SetupHandler* handler);
    void run() override {
        startBLEServer();
        while (!done_) { delay(10); }  // callbacks set done_ = true after reboot()
    }
};
```

On receiving a BLE packet:
```cpp
SetupResult res = handler_->dispatchJSON(cmd, params);
// send res back via BLE
if (cmd == "done") { res = handler_->handleDone(); handler_->reboot(); }
```

### 2. Wire in LeafEdge

```cpp
setupTransport_ = new BLESetupTransport(&setupHandler_);
```

`SetupHandler` and all registered modules work unchanged. BLE automatically gets `setwifi`, `setmqtt`, `info`, `done`.

---

## How to add a new Setup Module

A new credential type (LoRa frequency, CAN node ID, etc.) requires **one new file** and **one line** in `LeafEdge`.

### 1. Create the module

`src/setup/modules/LoRaSetupModule.h/.cpp` implementing `ISetupModule`:
```cpp
bool LoRaSetupModule::canHandle(const char* cmd) const {
    return strcmp(cmd, "setlora") == 0;
}
SetupResult LoRaSetupModule::handleJSON(const char*, JsonObjectConst p) {
    return apply(p["freq"] | 868000000L, p["sf"] | 9);
}
SetupResult LoRaSetupModule::handleText(const char*, const String& args) {
    return apply(textToken(args, 0).toInt(), textToken(args, 1).toInt());
}
```

### 2. Register in LeafEdge

```cpp
setupHandler_.registerModule(new LoRaSetupModule(&config_, &logger_));
```

`SerialSetupTransport` automatically shows `setlora` in `help` and includes it in `info` output. No other changes.

---

## How to port to a new MCU

Porting leaf-edge to a new MCU (e.g. RP2350) touches exactly **four locations**. Everything else — Engine, CommandHandler, SetupHandler, all interfaces, all modules — is pure C++ and requires zero changes.

### 1. `platformio.ini` — new environment

```ini
[env:leaf-edge-rp2350]
platform  = raspberrypi
board     = rpipico2
framework = arduino
build_flags = -DMCU_RP2350=1
```

### 2. `board.h` — pin definitions for the new PCB

Either swap the file entirely per build, or make it conditional:
```c
#ifdef MCU_RP2350
  #define I2C_SDA_PIN   4
  #define UART_TX_PIN   0
  // ...
#else
  #define I2C_SDA_PIN   8   // ESP32-S3
  #define UART_TX_PIN  13
#endif
```

### 3. `src/platform/RP2350Platform.h/.cpp` — one new file

```cpp
void   RP2350Platform::restart()         { rp2040.reboot(); }
size_t RP2350Platform::freeHeap()  const { return rp2040.getFreeHeap(); }
void   RP2350Platform::deepSleep(uint64_t ms) { /* RP2350 sleep API */ }
```

### 4. `LeafEdge.cpp` — the single `#ifdef` point

All concrete registrations are collected here. This is the only place in the codebase that selects between MCUs:

```cpp
#ifdef MCU_RP2350
    platform_  = new RP2350Platform();
    transport_ = new CANTransport();
    engine_.registerDriver(new PWMDriverRP2350());
    // no WiFiSetupModule — CAN needs no WiFi credentials
#else
    platform_  = new ESP32Platform();
    auto* mqtt = new MQTTTransport();
    mqtt->configure(...);
    transport_ = mqtt;
    engine_.registerDriver(new PWMDriver());
    setupHandler_.registerModule(new WiFiSetupModule(&config_, &logger_));
    setupHandler_.registerModule(new MQTTSetupModule(&config_, &logger_));
#endif
```

The `#ifdef` is intentionally confined to this one location. Spreading it across drivers, handlers, or services would couple the business logic to MCU specifics — exactly what IPlatform and the registry pattern prevent.

---

## LED Variants

Two onboard status LED types are supported. The type is selected at build time via a `-D` flag in `platformio.ini` — **not** in `board.h`. `board.h` defines only the NVS key names used to look up pin numbers at runtime.

| Environment | Flag | Driver | Lib |
|---|---|---|---|
| `leaf-edge-node-2` | `-DLED_TYPE_RGB` | `RGBDriver` | — (ESP32 LEDC via `analogWrite`) |
| `leaf-edge-node-2-factory` | `-DLED_TYPE_RGB -DSERIAL_SETUP_JSON=1` | `RGBDriver` | — |
| `leaf-edge-node-3` | `-DLED_TYPE_WS2812B` | `WS2812Driver` | Adafruit NeoPixel |
| `leaf-edge-node-3-factory` | `-DLED_TYPE_WS2812B -DSERIAL_SETUP_JSON=1` | `WS2812Driver` | Adafruit NeoPixel |

**Pin provisioning:** GPIO numbers are NOT hardcoded in firmware. They come from `DeviceModel.systemPins` in Mycel Studio, pushed to the device via `system:configure` (MQTT) or `sethardware` (serial). The driver reads pins from NVS at construction time (`config_.getSystemPin(SYSP_WS2812_DATA)` / `SYSP_RGB_R/G/B`). If pins are not yet provisioned (value = -1), all LED operations are no-ops.

**`board.h` role:** Defines only the NVS key name constants (`SYSP_WS2812_DATA`, `SYSP_RGB_R/G/B`) and `LED_COUNT`. Concrete GPIO numbers never appear here.

**Driver files** are guarded with `#ifdef LED_TYPE_WS2812B` / `#ifdef LED_TYPE_RGB` so both compile to empty translation units for the wrong build target.

---

## How to decide: System Service vs. IOpDriver

> **IOpDriver** if the action makes sense in a user-uploaded JSON program (read sensor, control actuator).
>
> **CommandHandler** if the action is administrative and must not be triggerable from a program (OTA, WiFi reset, reboot).
>
> **ISetupModule** if the action is a one-time provisioning step (write credentials to NVS).

---

## Data Flow

Task boundaries are marked explicitly below — see Concurrency Architecture
above for why each hop exists.

```
Mycel Studio ──[ITransport]──► CommandHandler.processMessage()   [NetTask]
                                      │
                              registry lookup "runtime:configure"
                                      │
                              setDispatcher() job posted to engineJobQueue_
                                      │
              ═══════════ task boundary: NetTask → EngineTask ═══════════
                                      │
                              RuntimeModule.handleConfigure()   [EngineTask]
                                      │
                              ExecutionEngine.loadProgram()
                                      │
                              onProgramLoaded() ──► LeafEdge
                                   │                engineTaskMgr_.addTask(routine, interval)
                        ┌──────────┘  (every interval_ms or at HH:MM)
                       ▼
                 ExecutionEngine.executeRoutine()              [EngineTask]
                       │
                 dispatchOp() ──► IOpDriver.execute()  ──► Hardware
                       │
                 ExecContext (variables)
                       │
                 PUBLISH / SEND ──► LeafEdge::requestPublish()
                          │            (enqueues to netPublishQueue_)
              ═══════════ task boundary: EngineTask → NetTask ═══════════
                          │
                          └──[ITransport]──► Mycel Studio       [NetTask]
```

`system:update` follows the same NetTask → dedicated-task handoff pattern,
just to `OtaTask`/`otaJobQueue_` instead of `EngineTask`/`engineJobQueue_`.

**Provisioning flow (factory mode only):**
```
Physical channel  ──[ISetupTransport]──►  SetupHandler.dispatch()
                                               │
                                         ISetupModule.handle()
                                               │
                                         RuntimeConfig (NVS write)
                                               │
                                         handleDone() → reboot()
                                               │
                                    Normal boot with stored credentials
```

---

## Key Design Principles


**1. Firmware has no sensor knowledge.**
All sensor-specific interpretation, calibration, unit conversion, and application logic is defined in Mycel Studio. The firmware executes generic operations and publishes raw values.

**2. Programs are managed by Mycel Studio.**
Mycel Studio compiles and deploys runtime programs through `runtime:configure`. A configuration replaces the entire running program. The device executes the deployed program locally.

**3. Every extension point is a registry.**
`ExecutionEngine` has a driver registry. `SetupHandler` has a module registry. `CommandHandler` has a command registry. Adding a capability means registering one new object — never editing a dispatcher.

**4. Channels know nothing about commands.**
`SerialSetupTransport` does not know about `setwifi` or `setmqtt`. `ITransport` does not know what a routine is. Channels read/write bytes; logic lives elsewhere.


**5. Drivers own their hardware state.**
Pin configuration, bus handles, and caching live in the driver, not the engine.

**6. ExecContext is ephemeral.**
Variables live for exactly one routine execution. There is no cross-routine state.
`PulseCounterDriver` is the one exception: it holds a running interrupt-driven counter
per pin in the driver itself (not in `ExecContext`), because pulse counting must continue
between routine executions, not just during them. `READ_PULSE_COUNT` reads and resets that
counter — the driver owns this state exactly as principle 5 prescribes, the engine does not.

**7. Administrative actions never go through the engine.**
A buggy or malicious program must not be able to trigger OTA, WiFi reset, or reboot.

**8. Command handlers own their response.**
Handlers receive a `RespondFn` and call it when ready. `CommandHandler` never decides whether or when to respond — that is entirely the handler's concern. A handler that does not call `respond` sends no response (e.g. `runtime:exec` on success, where the SEND op is the response mechanism).
