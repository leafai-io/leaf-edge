#pragma once
#include <OneWire.h>
#include "../IOpDriver.h"

// Handles: ONEWIRE_READ, ONEWIRE_SEARCH
//
// Dallas / Maxim 1-Wire protocol driver.
//
//   ONEWIRE_READ   — runs a DS18B20-style "Convert T + Read Scratchpad"
//                    transaction and stores the raw 9-byte scratchpad as a hex
//                    string (same format as UART_READ format:"hex"). Feed it
//                    into PARSE_BYTES (int16_le + scale 0.0625).
//   ONEWIRE_SEARCH — enumerates every device on the bus and stores their 64-bit
//                    ROM codes as a space-separated list of 16-hex-char tokens
//                    (e.g. "28FF641FA1234567 28AB92C4D5560788"). Used by the
//                    cloud to discover which sensors are wired to a bus channel.
//
// Deliberately does NOT decode temperature: the 0.0625 °C/LSB factor is a
// DS18B20 spec constant, i.e. sensor knowledge, which by Key Design Principle 1
// (docs/architecture.md) lives in the cloud-authored program, not the firmware.
// The driver does protocol only: reset, ROM addressing, function commands, and
// CRC8 integrity checks (analogous to I2CDriver checking endTransmission()).
//
// Owns the OneWire bus instance and recreates it only when the pin changes
// (same pattern as SDI12Driver::ensureBus). Runs on EngineTask; the conversion
// wait in ONEWIRE_READ blocks that task for up to `convert_ms` — consistent with
// SDI12_CMD's measurement wait, other scheduled routines wait their turn.
class OneWireDriver : public IOpDriver {
public:
    OneWireDriver();
    ~OneWireDriver();

    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;

private:
    OneWire* bus_;
    int      currentPin_;

    bool handleRead  (JsonObjectConst op, ExecContext& ctx);
    bool handleSearch(JsonObjectConst op, ExecContext& ctx);

    void ensureBus(int pin);

    // Parse a 64-bit ROM code from an op field ("28FF641FA1234567", spaces and
    // colons tolerated). Returns 8 on success, 0 when the field is absent or
    // "skip" (→ SKIP ROM), -1 on a malformed value.
    static int parseRom(const char* s, uint8_t out[8]);

    // Append an 8-byte ROM as 16 uppercase hex chars (no separators) to `out`.
    static void appendRomHex(String& out, const uint8_t rom[8]);
};
