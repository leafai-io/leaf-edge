#pragma once
#include <SDI12.h>
#include "../IOpDriver.h"

// Handles: SDI12_CMD
// Owns the SDI12 bus instance and recreates it only when the pin changes.
class SDI12Driver : public IOpDriver {
public:
    SDI12Driver();
    ~SDI12Driver();

    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;

private:
    SDI12* bus_;
    int    currentPin_;

    void ensureBus(int pin);
};
