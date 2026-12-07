#include "DACDriver.h"
#include "../../diagnostics/SerialLock.h"

DACDriver::DACDriver(TwoWire* wire) : wire_(wire) {}

bool DACDriver::canHandle(const char* opName) const {
    return strcmp(opName, "DAC_WRITE") == 0;
}

bool DACDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    uint8_t  addr   = op["addr"] | 0x60u;
    uint16_t dacVal = 0;

    if (op.containsKey("percent")) {
        float pct = op["percent"] | 0.0f;
        if (pct < 0.0f)   pct = 0.0f;
        if (pct > 100.0f) pct = 100.0f;
        dacVal = (uint16_t)(pct / 100.0f * 4095.0f + 0.5f);
        serialPrintf("[DAC] addr=0x%02X percent=%.1f%% → val=%u\n", addr, pct, dacVal);

    } else if (op.containsKey("voltage")) {
        float voltage    = op["voltage"] | 0.0f;
        float gain       = op["gain"]    | 1.0f;
        float vdd        = op["vdd"]     | 3.3f;
        float dacVoltage = voltage / gain;
        if (dacVoltage < 0.0f) dacVoltage = 0.0f;
        if (dacVoltage > vdd)  dacVoltage = vdd;
        dacVal = (uint16_t)(dacVoltage / vdd * 4095.0f + 0.5f);
        serialPrintf("[DAC] addr=0x%02X voltage=%.2fV (gain=%.2f) → val=%u\n",
                      addr, voltage, gain, dacVal);

    } else {
        dacVal = op["value"] | 0u;
        if (dacVal > 4095) dacVal = 4095;
        serialPrintf("[DAC] addr=0x%02X raw val=%u\n", addr, dacVal);
    }

    // MCP4725 fast mode: 3-byte write
    uint8_t bytes[3] = {
        0x40,
        (uint8_t)(dacVal >> 4),
        (uint8_t)((dacVal & 0x0F) << 4)
    };

    wire_->beginTransmission(addr);
    wire_->write(bytes, 3);
    uint8_t err = wire_->endTransmission();

    if (err != 0) {
        serialPrintf("[DAC] DAC_WRITE error: %u (addr=0x%02X)\n", err, addr);
        return false;
    }
    return true;
}
