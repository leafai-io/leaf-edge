#include "PWMDriver.h"
#include "../../diagnostics/SerialLock.h"

bool PWMDriver::canHandle(const char* opName) const {
    return strcmp(opName, "PWM_WRITE") == 0;
}

bool PWMDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    int      pin        = op["pin"]        | -1;
    uint8_t  channel    = op["channel"]    | 0u;
    uint32_t freq       = op["freq"]       | 5000u;
    uint8_t  resolution = op["resolution"] | 8u;

    if (pin < 0) {
        serialPrintln("[PWM] PWM_WRITE: missing 'pin'");
        return false;
    }

    uint32_t maxVal = (1u << resolution) - 1;
    uint32_t duty;

    if (op.containsKey("percent")) {
        float pct = op["percent"] | 0.0f;
        if (pct < 0.0f)   pct = 0.0f;
        if (pct > 100.0f) pct = 100.0f;
        duty = (uint32_t)((pct / 100.0f) * maxVal + 0.5f);
    } else {
        duty = op["value"] | 0u;
        if (duty > maxVal) duty = maxVal;
    }

    ledcSetup(channel, freq, resolution);
    ledcAttachPin(pin, channel);
    ledcWrite(channel, duty);

    serialPrintf("[PWM] pin %d ch%u duty=%u/%u (%.1f%%) @ %uHz\n",
                  pin, channel, duty, maxVal, (duty * 100.0f) / maxVal, freq);
    return true;
}
