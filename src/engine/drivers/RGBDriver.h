#pragma once

#ifdef LED_TYPE_RGB

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "../IOpDriver.h"
#include "IStatusLed.h"

// ── RGBDriver ─────────────────────────────────────────────────────────────────
// Handles: RGB_WRITE  { "r": 0-255, "g": 0-255, "b": 0-255 }
//          RGB_CLEAR
//
// Pins come from NVS (DeviceModel.systemPins[SYSP_RGB_R/G/B]).
// Driven via analogWrite (ESP32 LEDC). If any pin < 0 (not provisioned),
// all operations are no-ops.
//
// This same instance is driven both as an IOpDriver (user program ops, engine
// thread) and as an IStatusLed (StatusIndicator, LedTask) — see
// docs/freertos-migration-plan.md. hwMutex_ serializes the two callers until
// Phase 3 gives the engine its own task with a queued hand-off instead.

class RGBDriver : public IOpDriver, public IStatusLed {
public:
    RGBDriver(int pinR, int pinG, int pinB);
    ~RGBDriver();

    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;

    void setColor(uint8_t r, uint8_t g, uint8_t b) override;
    void clear() override;

private:
    int  pinR_, pinG_, pinB_;
    bool initialized_;
    SemaphoreHandle_t hwMutex_;

    void ensureInit();
};

#endif // LED_TYPE_RGB
