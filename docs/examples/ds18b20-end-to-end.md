# End-to-end: reading a DS18B20 temperature sensor

This walks through the complete path from a blank device to a calibrated
temperature reading, using a DS18B20 (a cheap, common 1-Wire temperature
sensor) as the example. It's deliberately picked because it makes the
firmware's core design principle concrete: **leaf-edge never decodes sensor
data — you do, declaratively, in the JSON program.**

Nothing here is specific to leaf-edge's own cloud (Leaf AI) — this is the
exact same path a third-party client talking directly to the device over
MQTT would take.

## 1. Wire the sensor

DS18B20, externally powered (3 wires): VDD → 3V3, GND → GND, DATA → any free
GPIO (this example uses GPIO 5) with a 4.7 kΩ pull-up resistor between DATA
and 3V3.

## 2. Flash and provision

```bash
pio run -e leaf-edge-node-2 -t upload
pio device monitor -b 115200
```

In the serial prompt:

```
setserial MY-DEVICE-001
setwifi MySSID MyPassword
setmqtt broker.example.com 1883 mqttuser mqttpass
done
```

The device reboots into normal operation and connects to your MQTT broker.
Every device subscribes to and publishes on topics under its own serial
number:

| Topic | Direction | Purpose |
|---|---|---|
| `lai/devices/MY-DEVICE-001/command` | → device | send commands (provisioning done, this is how you configure routines) |
| `lai/devices/MY-DEVICE-001/command_response` | ← device | ack/error for a command |
| `lai/devices/MY-DEVICE-001/data` | ← device | sensor data published by the `SEND` op |

## 3. Try the sensor raw, without any decoding

Before writing a scheduled program, it's worth seeing the raw protocol
response once. Publish this to `lai/devices/MY-DEVICE-001/command` (e.g. with
`mosquitto_pub`, or any MQTT client):

```json
{
  "target": "runtime",
  "command": "exec",
  "parameters": {
    "ops": [
      { "op": "ONEWIRE_READ", "pin": 5, "rom": "skip", "store": "raw" },
      { "op": "PUBLISH", "field": "raw_scratchpad", "source": "raw" },
      { "op": "SEND" }
    ]
  }
}
```

You'll get a message on `.../data` with something like:

```json
{ "raw_scratchpad": "4B 01 4B 46 7F FF 0C 10 1C" }
```

This is the DS18B20's raw 9-byte scratchpad as a hex string — not a
temperature. The firmware stops here on purpose: it ran the 1-Wire "Convert T
+ Read Scratchpad" transaction, checked the CRC8, and handed you the bytes.
It does **not** know that byte 0–1 is a signed little-endian value scaled by
0.0625 °C — that's DS18B20 datasheet knowledge, and by design it doesn't live
in the firmware (see `docs/architecture.md`, "Key Design Principle 1", and the
header comment in `src/engine/drivers/OneWireDriver.h`).

## 4. Add the decode step — still no firmware change

The `PARSE_BYTES` op lets you express that datasheet knowledge *in the
program itself*. Send this to `.../command` instead:

```json
{
  "target": "runtime",
  "command": "configure",
  "parameters": {
    "routines": {
      "measure_temp": [
        { "op": "ONEWIRE_READ", "pin": 5, "rom": "skip", "store": "raw" },
        { "op": "PARSE_BYTES", "source": "raw", "fields": [
          { "name": "temperature", "offset": 0, "length": 2, "type": "int16_le", "scale": 0.0625, "decimals": 2 }
        ]},
        { "op": "PUBLISH", "field": "temperature", "source": "temperature" },
        { "op": "SEND" }
      ]
    },
    "schedule": [
      { "routine": "measure_temp", "interval_ms": 60000 }
    ]
  }
}
```

`runtime:configure` persists this to NVS — it survives reboots and now runs
every 60 seconds on its own. You'll get an ack on `.../command_response`
(`"success": true`), and from then on a message like this on `.../data` once
a minute:

```json
{ "temperature": 21.69 }
```

## The takeaway

For a different sensor — a different 1-Wire part, an I2C sensor, an SDI-12
probe, a UART/Modbus device — the shape is identical: pick the matching op
from [`docs/ops.md`](../ops.md) for the protocol, read the sensor's datasheet
for how to interpret its raw response, and express that with `PARSE_BYTES` (or
plain arithmetic if the sensor already returns ASCII, as most SDI-12 sensors
do). The firmware's job ends at "protocol executed correctly, bytes
returned" — everything after that is your program, not a firmware feature
request.
