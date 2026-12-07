#include "ADCDriver.h"
#include "../../diagnostics/SerialLock.h"

bool ADCDriver::canHandle(const char* opName) const {
    return strcmp(opName, "READ_ADC") == 0;
}

bool ADCDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    int pin = op["pin"] | -1;
    if (pin < 0) {
        serialPrintln("[ADC] READ_ADC: missing 'pin'");
        return false;
    }

    const char* storeName = op["store"] | "result";
    ctx.set(String(storeName), String(analogRead(pin)));
    return true;
}
