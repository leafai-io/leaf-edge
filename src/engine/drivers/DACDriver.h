#pragma once
#include <Wire.h>
#include "../IOpDriver.h"

// Handles: DAC_WRITE (MCP4725 12-bit I2C DAC, fast mode)
class DACDriver : public IOpDriver {
public:
    explicit DACDriver(TwoWire* wire = &Wire);

    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;

private:
    TwoWire* wire_;
};
