#include "SDI12Driver.h"
#include "../../diagnostics/SerialLock.h"

SDI12Driver::SDI12Driver() : bus_(nullptr), currentPin_(-1) {}

SDI12Driver::~SDI12Driver() {
    if (bus_) { bus_->end(); delete bus_; }
}

bool SDI12Driver::canHandle(const char* opName) const {
    return strcmp(opName, "SDI12_CMD") == 0;
}

void SDI12Driver::ensureBus(int pin) {
    if (bus_ && currentPin_ == pin) return;
    if (bus_) { bus_->end(); delete bus_; bus_ = nullptr; }
    bus_ = new SDI12(pin);
    bus_->begin();
    currentPin_ = pin;
    delay(100);
}

bool SDI12Driver::execute(JsonObjectConst op, ExecContext& ctx) {
    int pin = op["pin"] | -1;
    if (pin < 0) {
        serialPrintln("[SDI12] SDI12_CMD: missing 'pin'");
        return false;
    }

    const char* cmd = op["cmd"] | "";
    if (!strlen(cmd)) {
        serialPrintln("[SDI12] SDI12_CMD: missing 'cmd'");
        return false;
    }

    uint32_t timeoutMs = op["timeout_ms"] | 1000u;

    ensureBus(pin);
    bus_->clearBuffer();
    String cmdStr(cmd);
    bus_->sendCommand(cmdStr);

    uint32_t deadline = millis() + timeoutMs;
    String   result;
    bool     done = false;

    while (!done && millis() < deadline) {
        while (bus_->available()) {
            char c = (char)bus_->read();
            if (c == '\n') { done = true; break; }
            if (c != '\r') result += c;
        }
        if (!done) delay(1);
    }

    result.trim();
    ctx.set(String(op["store"] | "result"), result);

    serialPrintf("[SDI12] '%s' → '%s'\n", cmd, result.c_str());
    return true;
}
