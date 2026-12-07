#pragma once

#ifdef LED_TYPE_WS2812B

#include <Adafruit_NeoPixel.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "../IOpDriver.h"
#include "IStatusLed.h"
#include "../../../board.h"

// ── WS2812Driver ──────────────────────────────────────────────────────────────
// Handles: WS2812_WRITE  { "pin": <gpio>, "r": 0-255, "g": 0-255, "b": 0-255 }
//          WS2812_CLEAR  { "pin": <gpio> }
//
// Pin comes from NVS (DeviceModel.systemPins[SYSP_WS2812_DATA]).
// If pin < 0 (not yet provisioned), all operations are no-ops.
//
// This same instance is driven both as an IOpDriver (user program ops, engine
// thread) and as an IStatusLed (StatusIndicator, LedTask) — see
// docs/freertos-migration-plan.md. hwMutex_ serializes the two callers until
// Phase 3 gives the engine its own task with a queued hand-off instead.

class WS2812Driver : public IOpDriver, public IStatusLed {
public:
    explicit WS2812Driver(int pin);
    ~WS2812Driver();

    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;

    void setColor(uint8_t r, uint8_t g, uint8_t b) override;
    void clear() override;

private:
    int                pin_;
    Adafruit_NeoPixel* strip_;
    SemaphoreHandle_t  hwMutex_;

    void ensureInit();
};

#endif // LED_TYPE_WS2812B
