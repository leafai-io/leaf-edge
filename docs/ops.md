# Leaf Edge — Execution Engine Op Reference

Programs are JSON objects sent via `runtime:configure`. Each routine is a named array of ops
executed sequentially. If any op returns an error, the routine aborts at that step.

```json
{
  "routines": {
    "my_routine": [ ...ops... ]
  },
  "schedule": [
    { "routine": "my_routine", "interval_ms": 60000 }
  ]
}
```

---

## Context Variables

Ops share state through a **context** (key-value store, string values) that lives for the
duration of one routine execution. Ops write into it via `"store"`, read from it via `"source"`.

---

## UART

### UART_WRITE

Sends bytes over Serial2 (hardware UART). Supports binary and ASCII protocols.

```json
{
  "op":     "UART_WRITE",
  "bytes":  [2, 7, 1, 1, 13, 112],
  "rx":     14,
  "tx":     13,
  "baud":   9600,
  "de_re":  16
}
```

| Field    | Type    | Default       | Description |
|----------|---------|---------------|-------------|
| `bytes`  | array   | —             | Raw byte array (binary protocol). If omitted, uses `data` string instead |
| `data`   | string  | —             | ASCII string to send. Supports `\r` and `\n` escape sequences. Can read from context via `"source"` |
| `rx`     | int     | previously configured pin | RX GPIO pin. **Required on the first `UART_WRITE` of a routine** (nothing to fall back to yet) |
| `tx`     | int     | previously configured pin | TX GPIO pin. Same requirement as `rx` |
| `baud`   | int     | previously configured baud, else 9600 | Baud rate |
| `de_re`  | int     | previously configured de_re pin, else -1 (disabled) | RS485 DE/RE direction pin. Set HIGH before write, LOW after. **Required for RS485** on the first `UART_WRITE` |

> UART is reconfigured only when `rx`, `tx`, or `baud` differ from the previous op. A later `UART_WRITE` in the same routine (e.g. sending a follow-up command after a `UART_POLL`) can omit `rx`/`tx`/`baud`/`de_re` entirely to reuse the port opened by the first one.

---

### UART_READ

Reads bytes from Serial2 into a context variable.

```json
{
  "op":         "UART_READ",
  "len":        21,
  "timeout_ms": 1000,
  "format":     "hex",
  "store":      "raw"
}
```

| Field        | Type   | Default | Description |
|--------------|--------|---------|-------------|
| `len`        | int    | 64      | Maximum bytes to read |
| `timeout_ms` | int    | 1000    | Wait timeout in ms |
| `format`     | string | `""`    | `"hex"` → stores as `"01 13 10 0C"`. Omit for ASCII |
| `until`      | string | —       | Stop reading at this character (ASCII mode only) |
| `store`      | string | `"result"` | Context variable to write result into |

> Always returns true (even on timeout with 0 bytes). An empty result means no data arrived.

---

### UART_POLL

Sends a command repeatedly until a specific byte in the response matches an expected value.
Useful for sensors that need polling to confirm measurement readiness.
**Aborts the routine if condition is never met within `max_retries`.**

```json
{
  "op":             "UART_POLL",
  "bytes":          [0, 8, 1, 192, 183],
  "de_re":          16,
  "read_len":       6,
  "check_offset":   3,
  "check_value":    1,
  "max_retries":    15,
  "retry_delay_ms": 200,
  "timeout_ms":     500,
  "store":          "state_resp"
}
```

| Field             | Type  | Default | Description |
|-------------------|-------|---------|-------------|
| `bytes`           | array | **required** | Command to send on each attempt |
| `de_re`           | int   | -1      | RS485 direction pin |
| `read_len`        | int   | 6       | Bytes to read per attempt |
| `check_offset`    | int   | 0       | Byte index in response to inspect |
| `check_value`     | int   | 1       | Expected value at `check_offset` |
| `max_retries`     | int   | 10      | Maximum attempts before aborting |
| `retry_delay_ms`  | int   | 100     | Wait between attempts in ms |
| `timeout_ms`      | int   | 1000    | UART read timeout per attempt |
| `store`           | string | —      | If set, stores the last successful response as hex string |

---

## SDI-12

### SDI12_CMD

Sends an ASCII SDI-12 command on a single-wire bus and reads the response.
SDI-12 is always request/response — send and receive happen in one op.

```json
{
  "op":         "SDI12_CMD",
  "pin":        5,
  "cmd":        "0M!",
  "timeout_ms": 1000,
  "store":      "sdi_ack"
}
```

| Field        | Type   | Default    | Description |
|--------------|--------|------------|-------------|
| `pin`        | int    | **required** | GPIO data pin (single-wire SDI-12 bus) |
| `cmd`        | string | **required** | ASCII command string (e.g. `"0M!"`, `"0D0!"`, `"?!"`) |
| `timeout_ms` | int    | 1000       | Max time to wait for response in ms |
| `store`      | string | `"result"` | Context variable to store the ASCII response |

**Response format:**
- `aM!` → `atttnn` — address, seconds-to-ready (3 digits), number of values (2 digits). Example: `"0002"` = ready in 0 seconds, 2 values.
- `aD0!` → `a+v1+v2-v3...` — address followed by values with `+`/`-` sign. Example: `"0+23.50+0.342"`.
- The stored string is trimmed and has `\r\n` stripped.

> Returns true even if no response received (empty string stored).
> The SDI-12 bus pin is initialized once and reused across ops on the same pin.

**Typical two-step measurement:**

```json
{ "op": "SDI12_CMD", "pin": 5, "cmd": "0M!",  "store": "sdi_ack"  },
{ "op": "WAIT",      "ms":  1000 },
{ "op": "SDI12_CMD", "pin": 5, "cmd": "0D0!", "store": "sdi_data" },
{ "op": "PUBLISH",   "field": "raw_sdi", "source": "sdi_data"      },
{ "op": "SEND" }
```

> Use `WAIT` with a fixed duration from the sensor datasheet. Use `PARSE_SDI12` with
> `format: "ack"` to extract the seconds field, and `format: "data"` to split the
> value list into named fields.

---

## 1-Wire

### ONEWIRE_READ

Runs a Dallas/Maxim 1-Wire "Convert T + Read Scratchpad" transaction (DS18B20,
DS18S20, DS1822) and stores the **raw 9-byte scratchpad** as a hex string —
same format as `UART_READ` with `format: "hex"`. The firmware does not decode
the temperature: feed the result into `PARSE_BYTES` (`int16_le`, `scale: 0.0625`).

```json
{
  "op":         "ONEWIRE_READ",
  "pin":        5,
  "rom":        "skip",
  "parasite":   false,
  "convert_ms": 750,
  "store":      "raw"
}
```

| Field        | Type   | Default | Description |
|--------------|--------|---------|-------------|
| `pin`        | int    | **required** | GPIO data pin (single-wire bus, 4.7 kΩ pull-up to 3V3) |
| `rom`        | string | `"skip"` | 64-bit ROM code as 16 hex chars (`"28FF641FA1234567"`, spaces/colons tolerated) to address one sensor on a multi-drop bus. `null`, omitted, or `"skip"` → SKIP ROM (single sensor). A malformed value aborts the routine. Set `null` in a profile — Leaf AI injects the sensor's ROM from `Sensor.busAddress` |
| `parasite`   | bool   | `false` | `false` = externally powered (VDD wired): the driver polls the bus and returns as soon as the conversion is done. `true` = parasitic power: the driver holds the bus high and waits the full `convert_ms` |
| `convert_ms` | int    | `750`   | Conversion time. Externally powered: hard ceiling for the poll (+100 ms margin). Parasitic: fixed wait. 12-bit ≈ 750, 11-bit ≈ 375, 10-bit ≈ 188, 9-bit ≈ 94 |
| `store`      | string | `"result"` | Context variable for the hex scratchpad (e.g. `"4B 01 4B 46 7F FF 0C 10 1C"`) |

> Aborts the routine if there is no presence pulse (nothing on the bus), if the
> scratchpad reads back all `0xFF` (bus stuck high), or if the scratchpad CRC8
> check fails.
> Scratchpad layout: byte 0 = temp LSB, 1 = temp MSB, 2 = TH, 3 = TL, 4 = config,
> 5–7 = reserved, 8 = CRC. Temperature register is signed, little-endian,
> 0.0625 °C per LSB.
> The conversion wait blocks the engine for its duration — like `SDI12_CMD`,
> other scheduled routines wait their turn.

**Example — DS18B20 every 60 s:**

```json
{
  "routines": {
    "measure_ds18b20": [
      { "op": "ONEWIRE_READ", "pin": null, "rom": "skip", "store": "raw" },
      { "op": "PARSE_BYTES", "source": "raw", "fields": [
        { "name": "temperature", "offset": 0, "length": 2, "type": "int16_le", "scale": 0.0625, "decimals": 2 }
      ]},
      { "op": "PUBLISH", "field": "temperature", "source": "temperature" },
      { "op": "SEND" }
    ]
  },
  "schedule": [
    { "routine": "measure_ds18b20", "interval_ms": 60000 }
  ]
}
```

> `"pin": null` is a placeholder — the backend injects the real GPIO when the
> sensor is activated. For a multi-drop bus, `"rom": null` is injected the same
> way with the sensor's bus address.

---

### ONEWIRE_SEARCH

Enumerates every device on the 1-Wire bus and stores their 64-bit ROM codes as a
**space-separated list** of 16-hex-char tokens. Used by Leaf AI to discover which
sensors are wired to a bus channel before the user assigns profiles to them
(`POST /devices/:id/channels/:index/scan`).

```json
{
  "op":    "ONEWIRE_SEARCH",
  "pin":   5,
  "max":   32,
  "store": "roms"
}
```

| Field   | Type   | Default | Description |
|---------|--------|---------|-------------|
| `pin`   | int    | **required** | GPIO data pin |
| `max`   | int    | `32`    | Safety ceiling — stop after this many devices so a shorted/noisy bus can't spin forever |
| `store` | string | `"result"` | Context variable for the ROM list (e.g. `"28FF641FA1234567 28AB92C4D5560788"`) |

> Always returns true. An empty bus stores an empty string — that is a valid
> answer, not an error (the caller tells "no devices" from "device never replied"
> by whether a response arrives at all).
> Devices whose ROM comes back with a bad CRC are silently skipped.

**Example — one-shot scan via `runtime:exec`:**

```json
{
  "target": "runtime",
  "command": "exec",
  "parameters": {
    "ops": [
      { "op": "ONEWIRE_SEARCH", "pin": 5, "store": "roms" },
      { "op": "PUBLISH", "field": "roms", "source": "roms" },
      { "op": "SEND" }
    ]
  }
}
```

---

## I2C

### I2C_WRITE

Writes bytes to an I2C device.

```json
{
  "op":   "I2C_WRITE",
  "addr": 64,
  "data": [0x01, 0x10]
}
```

| Field  | Type          | Default | Description |
|--------|---------------|---------|-------------|
| `addr` | int           | **required** | I2C device address (decimal) |
| `data` | array/string  | —       | Bytes to write. Array of ints or raw string |

---

### I2C_READ

Reads bytes from an I2C device.

```json
{
  "op":         "I2C_READ",
  "addr":       64,
  "len":        2,
  "timeout_ms": 500,
  "store":      "i2c_result"
}
```

| Field        | Type   | Default | Description |
|--------------|--------|---------|-------------|
| `addr`       | int    | **required** | I2C device address (decimal) |
| `len`        | int    | 1       | Number of bytes to request |
| `skip`       | int    | 0       | Bytes to discard from the start of the response (e.g. `1` for Atlas Scientific EZO sensors whose first byte is a response code) |
| `timeout_ms` | int    | 500     | Timeout waiting for device ready |
| `format`     | string | `"ascii"` | `"ascii"` stops at the first `0x00` byte and trims — fine for text-protocol peripherals (e.g. EZO). `"hex"` keeps every byte (incl. `0x00`) as a space-separated hex string, for sensors with a fixed-length binary reply (measurement + CRC words) — feed it straight into `PARSE_BYTES` |
| `store`      | string | `"result"` | Context variable to write result into |

Example reading a 6-byte binary reply (e.g. a temperature/humidity sensor's measurement + CRC words) for `PARSE_BYTES`:

```json
{ "op": "I2C_READ", "addr": 68, "len": 6, "format": "hex", "store": "raw" }
```

---

### DAC_WRITE

Writes a value to an MCP4725 12-bit I2C DAC. Accepts percent, voltage (with optional amplifier gain), or raw 12-bit value. Uses fast mode — no EEPROM write.

```json
{ "op": "DAC_WRITE", "addr": 96, "percent": 75 }
```

```json
{ "op": "DAC_WRITE", "addr": 96, "voltage": 5.0, "gain": 3.06 }
```

```json
{ "op": "DAC_WRITE", "addr": 96, "value": 3072 }
```

| Field     | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `addr`    | int   | 96      | I2C address of the MCP4725 (0x60 = 96 decimal) |
| `percent` | float | —       | Output as 0–100% of full scale. Takes priority over `voltage` and `value` |
| `voltage` | float | —       | Desired final output voltage. Divided by `gain` to get the DAC input voltage |
| `gain`    | float | 1.0     | Amplifier gain factor (e.g. `3.06` for LM358 setup → 0–10.1V output range) |
| `vdd`     | float | 3.3     | DAC supply voltage in volts |
| `value`   | int   | 0       | Raw 12-bit value (0–4095). Used when neither `percent` nor `voltage` is given |

> Priority: `percent` → `voltage` → `value`
> To turn off: `"percent": 0` or `"value": 0`

---

## Status LED

Available only in the matching build variant (`LED_TYPE_WS2812B` or `LED_TYPE_RGB`). Pin numbers come from NVS — set via `system:configure` or the `sethardware` serial command.

### WS2812_WRITE *(LED_TYPE_WS2812B)*

Sets all LEDs on the WS2812B strip to an RGB color.

```json
{ "op": "WS2812_WRITE", "pin": null, "r": 0, "g": 64, "b": 0 }
```

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `pin` | int  | null    | GPIO data pin. Use `null` — injected from `DeviceModel.systemPins["ws2812_data"]` |
| `r`   | int  | 0       | Red channel 0–255 |
| `g`   | int  | 0       | Green channel 0–255 |
| `b`   | int  | 0       | Blue channel 0–255 |

---

### WS2812_CLEAR *(LED_TYPE_WS2812B)*

Turns all LEDs off.

```json
{ "op": "WS2812_CLEAR", "pin": null }
```

---

### RGB_WRITE *(LED_TYPE_RGB)*

Sets a 3-pin RGB LED to a color via PWM (`analogWrite`).

```json
{ "op": "RGB_WRITE", "r": 0, "g": 64, "b": 0 }
```

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `r`   | int  | 0       | Red channel 0–255. Use `null` to inject from `params` when dispatched via `POST /devices/:id/command` |
| `g`   | int  | 0       | Green channel 0–255 |
| `b`   | int  | 0       | Blue channel 0–255 |

> Pins come from NVS (keys `rgb_r`, `rgb_g`, `rgb_b`) — not from the op itself. The driver reads them at construction from `RuntimeConfig`.

---

### RGB_CLEAR *(LED_TYPE_RGB)*

Turns the RGB LED off (all channels to 0).

```json
{ "op": "RGB_CLEAR" }
```

---

## GPIO / Analog

### READ_ADC

Reads a raw 12-bit ADC value (0–4095) from an analog pin.

```json
{
  "op":    "READ_ADC",
  "pin":   34,
  "store": "adc_raw"
}
```

| Field   | Type   | Default    | Description |
|---------|--------|------------|-------------|
| `pin`   | int    | **required** | GPIO pin number |
| `store` | string | `"result"` | Context variable to write value into |

---

### READ_PULSE_COUNT

Reads the number of rising edges counted on a GPIO pin since the last read, then resets the
counter. Unlike every other op, counting happens continuously in the background (interrupt-driven)
between routine executions — not just during the op itself. Used for pulse-output flow sensors
(e.g. YF-S401/YF-S201 hall-effect flow sensors).

```json
{
  "op":       "READ_PULSE_COUNT",
  "pin":      4,
  "store":    "pulses",
  "store_dt": "dt_ms"
}
```

| Field         | Type   | Default         | Description |
|---------------|--------|-----------------|-------------|
| `pin`         | int    | **required**    | GPIO pin connected to the sensor's pulse output |
| `store`       | string | `"pulses"`      | Context variable to write the pulse count into |
| `store_dt`    | string | —               | Optional context variable to write the elapsed time (ms) since the last read into |
| `debounce_us` | int    | `300`           | Minimum spacing (µs) between counted edges — rejects mechanical/electrical chatter (e.g. a flow sensor's impeller vibrating under turbulent/restricted flow). Only read on the pin's first use (see below); set to `0` to disable. |
| `mode`        | string | `"INPUT_PULLUP"`| Pin pull mode: `"INPUT_PULLUP"`, `"INPUT"`, `"INPUT_PULLDOWN"` — same vocabulary as `SET_PIN`'s `mode`. Only read on the pin's first use. |
| `edge`        | string | `"RISING"`      | Interrupt trigger edge: `"RISING"`, `"FALLING"`, `"CHANGE"`. Only read on the pin's first use. |

> The pin is configured with `mode`/`edge` and an interrupt is attached the first time it is used —
> this happens once per pin, not on every op call, and `debounce_us`/`mode`/`edge` are fixed at that
> point for the pin's lifetime. The counter (and the elapsed-time clock) resets on every read, so no
> pulses are double-counted across routine runs.
> The firmware does **not** convert pulses to liters or a flow rate — send the raw count and
> elapsed time and do the pulses-per-liter conversion in the program/cloud, consistent with every
> other raw-value op.

**Example — flow sensor read every 60s:**

```json
{
  "routines": {
    "measure_flow": [
      { "op": "READ_PULSE_COUNT", "pin": 4, "store": "pulses", "store_dt": "dt_ms" },
      { "op": "PUBLISH", "field": "pulses", "source": "pulses" },
      { "op": "PUBLISH", "field": "dt_ms",  "source": "dt_ms"  },
      { "op": "SEND" }
    ]
  },
  "schedule": [
    { "routine": "measure_flow", "interval_ms": 60000 }
  ]
}
```

> Leaf AI computes `flow_L_min = (pulses / pulses_per_liter) / (dt_ms / 60000)` server-side from
> the raw fields — the pulses-per-liter constant for the specific sensor model lives in the cloud,
> not in this program.

---

### SET_PIN

Sets a GPIO pin mode and/or output value.

```json
{
  "op":    "SET_PIN",
  "pin":   5,
  "mode":  "OUTPUT",
  "value": 1
}
```

| Field   | Type   | Default    | Description |
|---------|--------|------------|-------------|
| `pin`   | int    | **required** | GPIO pin number |
| `mode`  | string | `"OUTPUT"` | `"OUTPUT"`, `"INPUT"`, `"INPUT_PULLUP"` |
| `value` | int    | 0          | Output value: `1` = HIGH, `0` = LOW (OUTPUT mode only) |

---

### PWM_WRITE

Sets a GPIO pin to a PWM duty cycle using the ESP32 LEDC peripheral.
Used for fan speed, pump speed, dimmers, and MOSFET analog control.

```json
{ "op": "PWM_WRITE", "pin": 2, "percent": 75, "freq": 1000 }
```

```json
{ "op": "PWM_WRITE", "pin": 2, "value": 192 }
```

```json
{ "op": "PWM_WRITE", "pin": 2, "percent": 0 }
```

| Field        | Type  | Default | Description |
|--------------|-------|---------|-------------|
| `pin`        | int   | **required** | GPIO pin number |
| `percent`    | float | —       | Duty cycle 0–100%. Takes priority over `value` |
| `value`      | int   | 0       | Raw duty cycle 0–255 (for 8-bit resolution). Used when `percent` is absent |
| `freq`       | int   | 5000    | PWM frequency in Hz |
| `resolution` | int   | 8       | Bit resolution (8 = 0–255, 10 = 0–1023) |
| `channel`    | int   | 0       | LEDC channel (0–7). Use different channels for independent PWM pins |

> `percent: 0` or `value: 0` turns the output off without releasing the pin.
> Call with the same `channel` across ops to update the same LEDC output.

---

## Timing

### WAIT

Blocks execution for a fixed duration.

```json
{
  "op": "WAIT",
  "ms": 1000
}
```

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `ms`  | int  | 0       | Duration to wait in milliseconds |

---

## Data Parsing

### PARSE_BYTES

Parses a hex string (from context) into named numeric fields using declarative field definitions.
All parsing rules come from the program — the firmware has no built-in sensor knowledge.

```json
{
  "op":     "PARSE_BYTES",
  "source": "raw",
  "fields": [
    { "name": "temperature", "offset": 3,  "length": 2, "type": "uint16_le", "scale": 0.0625, "decimals": 2 },
    { "name": "bulk_ec",     "offset": 5,  "length": 2, "type": "uint16_le", "scale": 0.001,  "decimals": 3 },
    { "name": "vwc_soil",    "offset": 9,  "length": 2, "type": "uint16_le", "scale": 0.1,    "decimals": 1 }
  ]
}
```

| Field    | Type   | Default | Description |
|----------|--------|---------|-------------|
| `source` | string | `"raw"` | Context variable holding the hex string (e.g. `"01 13 10 0C"`) |
| `fields` | array  | **required** | Field definitions (see below) |

**Field definition:**

| Key        | Type   | Default | Description |
|------------|--------|---------|-------------|
| `name`     | string | **required** | Context variable name to store the result |
| `offset`   | int    | 0       | Byte offset in the response buffer |
| `length`   | int    | 1       | Number of bytes to read |
| `type`     | string | `"uint8"` | Data type: `uint8`, `int8`, `uint16_le`, `uint16_be`, `int16_le`, `int16_be` |
| `scale`    | float  | 1.0     | Multiply raw value by this factor |
| `add`      | float  | 0.0     | Add this to the scaled value |
| `decimals` | int    | 2       | Decimal places for string representation |

> Fields that are out of bounds are skipped with a warning (routine continues).
> If `source` is empty, the op aborts the routine.

---

### PARSE_SDI12

Parses an SDI-12 ASCII response (stored by `SDI12_CMD`) into named context variables.
Supports two formats that match the two phases of an SDI-12 measurement.

#### format: "ack" — `aM!` response (`atttnn`)

Extracts the seconds-to-ready and value-count fields from the acknowledge string.

```json
{
  "op":      "PARSE_SDI12",
  "source":  "sdi_ack",
  "format":  "ack",
  "seconds": "wait_s",
  "count":   "val_count"
}
```

| Field     | Type   | Default    | Description |
|-----------|--------|------------|-------------|
| `source`  | string | `"result"` | Context variable holding the ack string |
| `seconds` | string | —          | Context variable to store the 3-digit seconds field (`ttt`) |
| `count`   | string | —          | Context variable to store the 2-digit value count field (`nn`) |

Both `seconds` and `count` are optional — omit either to skip storing it.

> Aborts the routine if `source` is empty or the string is shorter than 6 characters.

#### format: "data" — `aD0!` response (`a+v1+v2-v3...`)

Splits the signed value list into named fields by zero-based index.

```json
{
  "op":     "PARSE_SDI12",
  "source": "sdi_data",
  "format": "data",
  "fields": [
    { "name": "temp", "index": 0, "decimals": 2 },
    { "name": "vwc",  "index": 1, "decimals": 3 }
  ]
}
```

| Field    | Type   | Default    | Description |
|----------|--------|------------|-------------|
| `source` | string | `"result"` | Context variable holding the data string |
| `fields` | array  | **required** | Field definitions (see below) |

**Field definition:**

| Key        | Type   | Default | Description |
|------------|--------|---------|-------------|
| `name`     | string | **required** | Context variable name to store the result |
| `index`    | int    | **required** | Zero-based position in the `+v1+v2-v3` value list |
| `scale`    | float  | 1.0     | Multiply the parsed float by this factor |
| `add`      | float  | 0.0     | Add this to the scaled value |
| `decimals` | int    | 2       | Decimal places for string representation |

> Fields with an out-of-range index are skipped with a warning (routine continues).
> If `source` is empty, the op aborts the routine.

**Typical two-step measurement with parsing:**

```json
{ "op": "SDI12_CMD",   "pin": 5, "cmd": "0M!",  "store": "sdi_ack"  },
{ "op": "PARSE_SDI12", "source": "sdi_ack", "format": "ack", "seconds": "wait_s" },
{ "op": "WAIT",        "ms": 1000 },
{ "op": "SDI12_CMD",   "pin": 5, "cmd": "0D0!", "store": "sdi_data" },
{ "op": "PARSE_SDI12", "source": "sdi_data", "format": "data", "fields": [
    { "name": "temp", "index": 0, "decimals": 2 },
    { "name": "vwc",  "index": 1, "decimals": 3 }
]},
{ "op": "PUBLISH", "field": "Temp", "source": "temp" },
{ "op": "PUBLISH", "field": "VWC",  "source": "vwc"  },
{ "op": "SEND" }
```

> The `seconds` value from `PARSE_SDI12 ack` is a string — use a fixed `WAIT` unless you implement
> dynamic wait logic via `IF`.

---

## Publishing

### PUBLISH

Collects one field into the pending publish buffer. **Does not send anything immediately.**
Numeric strings are automatically converted to JSON numbers when SEND is called.

```json
{ "op": "PUBLISH", "field": "Soil Temp", "source": "temperature" }
```

```json
{ "op": "PUBLISH", "field": "sensor_type", "value": "SLT5007" }
```

| Field    | Type   | Default    | Description |
|----------|--------|------------|-------------|
| `field`  | string | `"value"`  | Field name in the outgoing JSON payload |
| `source` | string | —          | Context variable to read the value from |
| `value`  | string | —          | Literal value (used when `source` is absent or not found in context) |

---

### SEND

Flushes all fields collected by `PUBLISH` into a single MQTT message.
Numeric strings are serialized as JSON numbers automatically.

```json
{ "op": "SEND" }
```

```json
{ "op": "SEND", "topic": "sensors/6687C1AC/data" }
```

| Field   | Type   | Default        | Description |
|---------|--------|----------------|-------------|
| `topic` | string | device data topic | Optional topic override. If omitted, publishes to the configured device data topic |

> If no fields were collected (PUBLISH never called), SEND is a no-op (returns true).
> If MQTT is disconnected, SEND returns false and aborts the routine.

---

## Command Types

There are two ways to send ops to the device:

### `runtime:configure` — Scheduled program

Loads routines + schedule into NVS. Persists across reboots. Used for periodic sensor readings or timed actuator cycles.

```json
{
  "target": "runtime",
  "command": "configure",
  "parameters": {
    "routines": { ... },
    "schedule": [ ... ]
  }
}
```

### `runtime:exec` — One-shot execution

Executes an ops array immediately without a schedule. Not stored. Used for on-demand actuator control, calibration, or any single action.

```json
{
  "target": "runtime",
  "command": "exec",
  "parameters": {
    "ops": [ ... ]
  }
}
```

---

### `system:configure` — Write system pins to NVS

Stores a GPIO pin map in NVS. The device reads these at boot to initialize hardware that is not part of a sensor/actuator channel (e.g. status LED). Handled by `SystemModule` — not by the execution engine.

```json
{
  "target": "system",
  "command": "configure",
  "parameters": {
    "pins": {
      "rgb_r": 41,
      "rgb_g": 40,
      "rgb_b": 39
    }
  }
}
```

Sent automatically by Leaf AI when `DeviceModel.systemPins` is updated via `PATCH /device-models/:slug`. Can also be sent manually. Changes take effect immediately — no reboot required for LED drivers (they lazy-initialize on first use).

---

## Schedule Entry Types

Two formats can be mixed freely within the same `schedule` array.

### Interval-based (boot-relative)

Fires every `interval_ms` milliseconds from the time the device boots. Use for periodic sensor readings.

```json
{ "routine": "measure_ph", "interval_ms": 60000 }
```

### Time-based (NTP wall-clock)

Fires once per day at the given `HH:MM` in local time. Requires WiFi — NTP sync happens automatically after connect.

```json
{ "routine": "lights_on",  "time": "06:00", "timezone": 3600 }
{ "routine": "lights_off", "time": "22:00", "timezone": 3600 }
```

| Field | Type | Description |
|---|---|---|
| `routine` | string | Name of the routine to execute |
| `time` | string | `"HH:MM"` in 24h format |
| `timezone` | int | UTC offset in seconds (3600 = CET, 7200 = CEST, 0 = UTC) |

**Notes:**
- Time is checked every 30 seconds; routines fire at most once per minute
- If the device reboots at 14:00 and a routine is scheduled at 06:00, it waits until the next day
- If NTP has not synced yet (no WiFi), time-based routines are silently skipped until sync completes

### Example — Grow light (16h photoperiod) + hourly soil measurement

Relay on GPIO 38 switches grow lights. TEROS-12 on SDI-12 pin 4 measures soil every hour. Both schedules run in parallel from the same program.

```bash
curl -X POST https://api.example.com/v1/devices/LEAF-XXXX/command \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/json" \
  -d '{
  "target": "runtime",
  "command": "configure",
  "parameters": {
    "routines": {
      "lights_on": [
        { "op": "SET_PIN", "pin": 38, "mode": "OUTPUT", "value": 1 }
      ],
      "lights_off": [
        { "op": "SET_PIN", "pin": 38, "mode": "OUTPUT", "value": 0 }
      ],
      "measure_soil": [
        { "op": "SDI12_CMD",   "pin": 4, "cmd": "0M!", "timeout_ms": 1500, "store": "sdi_ack" },
        { "op": "WAIT",        "ms": 1000 },
        { "op": "SDI12_CMD",   "pin": 4, "cmd": "0D0!", "timeout_ms": 1000, "store": "sdi_data" },
        { "op": "PARSE_SDI12", "source": "sdi_data", "format": "data", "fields": [
            { "name": "vwc",  "index": 0, "decimals": 1 },
            { "name": "temp", "index": 1, "decimals": 2 },
            { "name": "ec",   "index": 2, "decimals": 3 }
        ]},
        { "op": "PUBLISH", "field": "VWC",  "source": "vwc"  },
        { "op": "PUBLISH", "field": "Temp", "source": "temp" },
        { "op": "PUBLISH", "field": "EC",   "source": "ec"   },
        { "op": "SEND" }
      ]
    },
    "schedule": [
      { "routine": "lights_on",    "time": "06:00", "timezone": 7200 },
      { "routine": "lights_off",   "time": "22:00", "timezone": 7200 },
      { "routine": "measure_soil", "interval_ms": 3600000 }
    ]
  }
}'
```

`timezone: 7200` = UTC+2 (MESZ/Sommer). Im Winter `3600` verwenden (MEZ). Kein automatisches DST.

---

## Actuator Patterns

All actuator control uses `runtime:exec` for on-demand commands or `runtime:configure` for scheduled cycles.

| Hardware | Op | Typical use |
|----------|----|-------------|
| Relay / digital output | `SET_PIN` + `WAIT` | Pumpe, Ventil, Licht |
| PWM / MOSFET | `PWM_WRITE` | Lüfter, Dimmer, Pumpengeschwindigkeit |
| MCP4725 DAC | `DAC_WRITE` | CO₂-Regler, EC-Dosierpumpe mit analogem Eingang |

### Relay — on / off

```json
{ "target": "runtime", "command": "exec", "parameters": {
  "ops": [
    { "op": "SET_PIN", "pin": 38, "mode": "OUTPUT", "value": 1 }
  ]
}}
```

```json
{ "target": "runtime", "command": "exec", "parameters": {
  "ops": [
    { "op": "SET_PIN", "pin": 38, "value": 0 }
  ]
}}
```

### Relay — timed pulse (e.g. dosing pump 10 s)

Blocks the routine for the duration. Other scheduled routines resume afterwards.

```json
{ "target": "runtime", "command": "exec", "parameters": {
  "ops": [
    { "op": "SET_PIN", "pin": 38, "mode": "OUTPUT", "value": 1 },
    { "op": "WAIT",    "ms": 10000 },
    { "op": "SET_PIN", "pin": 38, "value": 0 }
  ]
}}
```

### PWM — set speed / level (e.g. fan, MOSFET dimmer)

```json
{ "target": "runtime", "command": "exec", "parameters": {
  "ops": [
    { "op": "PWM_WRITE", "pin": 2, "percent": 75, "freq": 1000 }
  ]
}}
```

Turn off:

```json
{ "target": "runtime", "command": "exec", "parameters": {
  "ops": [
    { "op": "PWM_WRITE", "pin": 2, "percent": 0 }
  ]
}}
```

### PWM — scheduled cycle (e.g. fan on for 30 min every hour)

```json
{ "target": "runtime", "command": "configure", "parameters": {
  "routines": {
    "fan_on":  [ { "op": "PWM_WRITE", "pin": 2, "percent": 60, "freq": 1000 } ],
    "fan_off": [ { "op": "PWM_WRITE", "pin": 2, "percent": 0 } ]
  },
  "schedule": [
    { "routine": "fan_on",  "interval_ms": 3600000 },
    { "routine": "fan_off", "interval_ms": 5400000 }
  ]
}}
```

> The scheduler is not a cron — `interval_ms` is the time between starts of each routine.
> Offset timing (fan_on at :00, fan_off at :30) is achieved by staggering intervals from boot.

### DAC — set analog output (e.g. CO₂ controller, EC dosing pump)

The MCP4725 DAC sits at I2C address `0x60` (96 decimal). Use `percent` for simple control, `voltage` when the downstream device expects a specific voltage level.

```json
{ "target": "runtime", "command": "exec", "parameters": {
  "ops": [
    { "op": "DAC_WRITE", "addr": 96, "percent": 75 }
  ]
}}
```

With amplifier gain (e.g. LM358, gain 3.06 → output range 0–10.1 V):

```json
{ "target": "runtime", "command": "exec", "parameters": {
  "ops": [
    { "op": "DAC_WRITE", "addr": 96, "voltage": 5.0, "gain": 3.06 }
  ]
}}
```

Turn off:

```json
{ "target": "runtime", "command": "exec", "parameters": {
  "ops": [
    { "op": "DAC_WRITE", "addr": 96, "percent": 0 }
  ]
}}
```

### DAC — scheduled level change (e.g. CO₂ setpoint day/night)

Requires time-based scheduling (see **Time-Based Schedule** below).

```json
{ "target": "runtime", "command": "configure", "parameters": {
  "routines": {
    "co2_day":   [ { "op": "DAC_WRITE", "addr": 96, "voltage": 7.0, "gain": 3.06 } ],
    "co2_night": [ { "op": "DAC_WRITE", "addr": 96, "voltage": 4.0, "gain": 3.06 } ]
  },
  "schedule": [
    { "routine": "co2_day",   "time": "06:00", "timezone": 3600 },
    { "routine": "co2_night", "time": "22:00", "timezone": 3600 }
  ]
}}
```

---

## IF — Conditional Logic

Evaluates a condition against a stored context variable and executes an inline op array (`then` or `else`) depending on the result. The branch ops share the same context as the parent routine.

```json
{ "op": "IF", "source": "<var>", "<operator>": <value>, "then": [...], "else": [...] }
```

| Field | Type | Description |
|---|---|---|
| `source` | string | Context variable name (set by a previous `store`) |
| `lt` / `gt` / `lte` / `gte` | number | Numeric comparison (`<`, `>`, `≤`, `≥`) |
| `eq` / `ne` | number or string | Equal / not equal — numeric or string match |
| `then` | op array | Executed when condition is **true** |
| `else` | op array | Executed when condition is **false** (optional) |

Both `then` and `else` are optional. Nested IFs are supported.

### Example — Autonomous pH dosing

Measure pH every 5 minutes. If below 6.2 → dose pH-up for 3 seconds. If above 7.0 → dose pH-down. Publishes the measured value and a dosing event in every case.

```json
{ "target": "runtime", "command": "configure", "parameters": {
  "routines": {
    "check_and_dose": [
      { "op": "I2C_WRITE", "addr": 99, "data": [114] },
      { "op": "WAIT", "ms": 1000 },
      { "op": "I2C_READ",  "addr": 99, "len": 20, "skip": 1, "store": "ph" },
      { "op": "PUBLISH", "key": "ph", "source": "ph" },
      { "op": "IF", "source": "ph", "lt": 6.2,
        "then": [
          { "op": "SET_PIN", "pin": 38, "value": 1 },
          { "op": "WAIT", "ms": 3000 },
          { "op": "SET_PIN", "pin": 38, "value": 0 },
          { "op": "PUBLISH", "key": "event", "value": "dose_up" }
        ]
      },
      { "op": "IF", "source": "ph", "gt": 7.0,
        "then": [
          { "op": "SET_PIN", "pin": 39, "value": 1 },
          { "op": "WAIT", "ms": 3000 },
          { "op": "SET_PIN", "pin": 39, "value": 0 },
          { "op": "PUBLISH", "key": "event", "value": "dose_down" }
        ]
      },
      { "op": "SEND" }
    ]
  },
  "schedule": [
    { "routine": "check_and_dose", "interval_ms": 300000 }
  ]
}}
```

---

## Execution Behaviour

- Ops run **sequentially**. If any op returns an error, the routine aborts immediately.
- Context variables persist for the **duration of one routine run**, then are discarded.
- The same context carries variables across all ops within a routine (e.g. PARSE_BYTES → PUBLISH).
- IF branches share the same context as the parent routine.
- Maximum ops per routine: `ENGINE_MAX_OPS` (64).

---

## Complete Example — RS485 Binary Sensor (SLT5007)

```json
{
  "routines": {
    "measure_slt5007": [
      {
        "op": "UART_WRITE",
        "bytes": [2, 7, 1, 1, 13, 112],
        "rx": 14, "tx": 13, "baud": 9600, "de_re": 16
      },
      { "op": "UART_READ", "len": 6, "timeout_ms": 500, "format": "hex", "store": "ack" },
      {
        "op": "UART_POLL",
        "bytes": [0, 8, 1, 192, 183],
        "de_re": 16, "read_len": 6,
        "check_offset": 3, "check_value": 1,
        "max_retries": 15, "retry_delay_ms": 200, "timeout_ms": 500
      },
      { "op": "UART_WRITE", "bytes": [0, 19, 16, 60, 125], "de_re": 16 },
      { "op": "UART_READ",  "len": 21, "timeout_ms": 1000, "format": "hex", "store": "raw" },
      {
        "op": "PARSE_BYTES",
        "source": "raw",
        "fields": [
          { "name": "soil_temp", "offset": 3,  "length": 2, "type": "uint16_le", "scale": 0.0625, "decimals": 2 },
          { "name": "bulk_ec",   "offset": 5,  "length": 2, "type": "uint16_le", "scale": 0.001,  "decimals": 3 },
          { "name": "vwc_rock",  "offset": 7,  "length": 2, "type": "uint16_le", "scale": 0.1,    "decimals": 1 },
          { "name": "vwc_soil",  "offset": 9,  "length": 2, "type": "uint16_le", "scale": 0.1,    "decimals": 1 },
          { "name": "vwc_coco",  "offset": 11, "length": 2, "type": "uint16_le", "scale": 0.1,    "decimals": 1 },
          { "name": "pore_ec",   "offset": 15, "length": 2, "type": "uint16_le", "scale": 0.001,  "decimals": 3 }
        ]
      },
      { "op": "PUBLISH", "field": "sensor_type", "value": "SLT5007" },
      { "op": "PUBLISH", "source": "soil_temp",  "field": "Soil Temp" },
      { "op": "PUBLISH", "source": "bulk_ec",    "field": "EC Bulk"   },
      { "op": "PUBLISH", "source": "vwc_rock",   "field": "VWC Rock"  },
      { "op": "PUBLISH", "source": "vwc_soil",   "field": "VWC Soil"  },
      { "op": "PUBLISH", "source": "vwc_coco",   "field": "VWC Coco"  },
      { "op": "PUBLISH", "source": "pore_ec",    "field": "EC Pore"   },
      { "op": "SEND" }
    ]
  },
  "schedule": [
    { "routine": "measure_slt5007", "interval_ms": 60000 }
  ]
}
```
