#pragma once
#include "../IOpDriver.h"

// Handles: READ_ADC
class ADCDriver : public IOpDriver {
public:
    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;
};
