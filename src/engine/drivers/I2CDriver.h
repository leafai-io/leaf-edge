#pragma once
#include <Wire.h>
#include "../IOpDriver.h"

// Handles: I2C_WRITE, I2C_READ
class I2CDriver : public IOpDriver {
public:
    explicit I2CDriver(TwoWire* wire = &Wire);

    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;

private:
    TwoWire* wire_;

    bool handleWrite(JsonObjectConst op, ExecContext& ctx);
    bool handleRead (JsonObjectConst op, ExecContext& ctx);
};
