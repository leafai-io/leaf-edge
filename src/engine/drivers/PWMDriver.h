#pragma once
#include "../IOpDriver.h"

// Handles: PWM_WRITE (ESP32 LEDC peripheral)
class PWMDriver : public IOpDriver {
public:
    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;
};
