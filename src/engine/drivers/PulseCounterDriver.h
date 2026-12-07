#pragma once
#include "../IOpDriver.h"
#include <map>

// Handles: READ_PULSE_COUNT
//
// Counts rising edges on a GPIO pin via interrupt, continuously and independent
// of routine scheduling — unlike every other driver, the counter accumulates
// state *between* routine executions (attached once on first use, then runs
// in the background). READ_PULSE_COUNT reads the accumulated count and the
// elapsed time since the last read, then resets both. Unit conversion
// (pulses -> liters, rate calculation) stays out of the firmware and is done
// in the JSON program / cloud, consistent with every other raw-value driver.
class PulseCounterDriver : public IOpDriver {
public:
    ~PulseCounterDriver();

    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;

private:
    struct Counter {
        volatile uint32_t count        = 0;
        volatile uint64_t lastPulseUs  = 0;
        uint32_t          debounceUs   = 0;
        uint32_t          lastReadMs   = 0;
        // noInterrupts()/interrupts() only disable interrupts on the calling
        // core — not SMP-safe if the ISR fires on the other core of this
        // dual-core S3 while execute() (EngineTask) reads/resets count. A
        // per-pin spinlock, taken on both sides, is the ESP-IDF-idiomatic fix
        // (see docs/freertos-migration-plan.md, Phase 5).
        portMUX_TYPE      mux          = portMUX_INITIALIZER_UNLOCKED;
    };

    std::map<int, Counter*> counters_;

    Counter* getOrCreate(int pin, uint32_t debounceUs, uint8_t pinModeValue, int edgeMode);
    static void IRAM_ATTR onPulseISR(void* arg);
};
