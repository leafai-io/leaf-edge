#include "GPIODriver.h"
#include "../../diagnostics/SerialLock.h"

bool GPIODriver::canHandle(const char* opName) const {
    return strcmp(opName, "SET_PIN") == 0;
}

bool GPIODriver::execute(JsonObjectConst op, ExecContext& ctx) {
    int pin   = op["pin"]   | -1;
    int value = op["value"] | 0;
    const char* mode = op["mode"] | "OUTPUT";

    serialPrintf("[GPIO] SET_PIN: pin=%d value=%d mode=%s\n", pin, value, mode);

    if (pin < 0) {
        serialPrintln("[GPIO] SET_PIN: missing 'pin'");
        return false;
    }

    if (strcmp(mode, "OUTPUT") == 0 || strcmp(mode, "output") == 0) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, value ? HIGH : LOW);
        serialPrintf("[GPIO] SET_PIN: pin %d → %s\n", pin, value ? "HIGH" : "LOW");
    } else if (strcmp(mode, "INPUT") == 0 || strcmp(mode, "input") == 0) {
        pinMode(pin, INPUT);
        serialPrintf("[GPIO] SET_PIN: pin %d → INPUT\n", pin);
    } else if (strcmp(mode, "INPUT_PULLUP") == 0) {
        pinMode(pin, INPUT_PULLUP);
        serialPrintf("[GPIO] SET_PIN: pin %d → INPUT_PULLUP\n", pin);
    }

    return true;
}
