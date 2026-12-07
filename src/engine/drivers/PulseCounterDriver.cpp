#include "PulseCounterDriver.h"
#include "../../diagnostics/SerialLock.h"
#include "esp_timer.h"

PulseCounterDriver::~PulseCounterDriver() {
    for (auto& kv : counters_) {
        detachInterrupt(digitalPinToInterrupt(kv.first));
        delete kv.second;
    }
}

bool PulseCounterDriver::canHandle(const char* opName) const {
    return strcmp(opName, "READ_PULSE_COUNT") == 0;
}

// Mirrors GPIODriver's SET_PIN mode-string convention, so the same vocabulary
// works across both ops. Unrecognized/missing values fall back to the pin
// mode this driver always used before it became configurable.
static uint8_t parsePinMode(const char* mode) {
    if (strcmp(mode, "INPUT") == 0)          return INPUT;
    if (strcmp(mode, "INPUT_PULLDOWN") == 0) return INPUT_PULLDOWN;
    return INPUT_PULLUP;
}

// Same fallback rule as parsePinMode(): unrecognized/missing values keep the
// edge this driver always triggered on before it became configurable.
static int parseEdge(const char* edge) {
    if (strcmp(edge, "FALLING") == 0) return FALLING;
    if (strcmp(edge, "CHANGE") == 0)  return CHANGE;
    return RISING;
}

PulseCounterDriver::Counter* PulseCounterDriver::getOrCreate(int pin, uint32_t debounceUs, uint8_t pinModeValue, int edgeMode) {
    auto it = counters_.find(pin);
    if (it != counters_.end()) return it->second;

    Counter* c = new Counter();
    c->debounceUs = debounceUs;
    counters_[pin] = c;

    pinMode(pin, pinModeValue);
    attachInterruptArg(digitalPinToInterrupt(pin), onPulseISR, c, edgeMode);
    // Seed lastReadMs now, not on the first execute() — counting starts here,
    // so the first read's dt_ms must reflect this moment, not report 0 while
    // pulses may already have accumulated.
    c->lastReadMs = millis();
    serialPrintf("[Pulse] Attached interrupt on pin %d (debounce=%uus, mode=%u, edge=%d)\n",
                 pin, debounceUs, pinModeValue, edgeMode);

    return c;
}

void IRAM_ATTR PulseCounterDriver::onPulseISR(void* arg) {
    Counter* c = static_cast<Counter*>(arg);
    // esp_timer_get_time() is ROM/IRAM-resident and safe to call from ISR
    // context, unlike micros() which is not guaranteed to be.
    uint64_t nowUs = esp_timer_get_time();
    portENTER_CRITICAL_ISR(&c->mux);
    if (nowUs - c->lastPulseUs >= c->debounceUs) {
        c->count++;
        c->lastPulseUs = nowUs;
    }
    portEXIT_CRITICAL_ISR(&c->mux);
}

bool PulseCounterDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    int pin = op["pin"] | -1;
    if (pin < 0) {
        serialPrintln("[Pulse] READ_PULSE_COUNT: missing 'pin'");
        return false;
    }

    uint32_t debounceUs  = op["debounce_us"] | 300;
    const char* modeStr  = op["mode"] | "INPUT_PULLUP";
    const char* edgeStr  = op["edge"] | "RISING";
    Counter* c           = getOrCreate(pin, debounceUs, parsePinMode(modeStr), parseEdge(edgeStr));
    uint32_t nowMs       = millis();

    portENTER_CRITICAL(&c->mux);
    uint32_t count = c->count;
    c->count = 0;
    portEXIT_CRITICAL(&c->mux);

    uint32_t dtMs = nowMs - c->lastReadMs;
    c->lastReadMs = nowMs;

    ctx.set(String(op["store"] | "pulses"), String(count));

    const char* dtName = op["store_dt"] | "";
    if (strlen(dtName) > 0) ctx.set(String(dtName), String(dtMs));

    serialPrintf("[Pulse] READ_PULSE_COUNT: pin=%d count=%u dt=%ums\n", pin, count, dtMs);
    return true;
}
