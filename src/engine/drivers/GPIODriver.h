#pragma once
#include "../IOpDriver.h"

// Handles: SET_PIN
class GPIODriver : public IOpDriver {
public:
    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;
};
