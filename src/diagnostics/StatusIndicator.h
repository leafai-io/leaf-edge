#pragma once

#include <Arduino.h>
#include "../EdgeTypes.h"
#include "../engine/drivers/IStatusLed.h"

// ── StatusIndicator ─────────────────────────────────────────────────────────────
//
// Non-blocking status LED controller. Maps a LEDStatus to a color + animation
// pattern and renders it from the main loop via update() (millis-based, never
// blocks). Wraps any IStatusLed (WS2812 or RGB).
//
// Design notes:
//   • Steady "all good" state (RUNNING/OFF) writes the LED off *once* and then
//     stops touching it, so a running user program can freely drive the same
//     physical LED via WS2812_WRITE / RGB_WRITE without the status layer
//     clobbering it every frame.
//   • Animated states (connecting / error) redraw each frame while active.
//   • breatheOnce() plays a single fade-in/out "breath" and then returns to the
//     current base status — used to acknowledge a successful connect without
//     leaving the LED permanently on.

class StatusIndicator {
public:
    void begin(IStatusLed* led);

    // Set the persistent base status (applied immediately).
    void setStatus(LEDStatus s);

    // Play a single non-blocking "breath" (fade in → out) in the given color,
    // then return to the current base status.
    void breatheOnce(uint8_t r, uint8_t g, uint8_t b);

    // Must be called every main-loop iteration. Drives all animations.
    void update();

private:
    // Planned to become LedTask-exclusive (see docs/freertos-migration-plan.md):
    // update() will run on its own ~25ms-cadence task instead of being pumped
    // manually from blocking call sites (e.g. the OTA progress callback).
    IStatusLed* led_ = nullptr;
    LEDStatus   base_ = LEDStatus::OFF;
    bool        dirty_ = true;          // base state needs a (re)write

    // One-shot breath overlay
    bool     oneShotActive_ = false;
    uint8_t  osR_ = 0, osG_ = 0, osB_ = 0;
    uint32_t oneShotStart_ = 0;

    uint32_t lastFrame_ = 0;            // frame throttle for animated states

    void writeSolid(uint8_t r, uint8_t g, uint8_t b);
    void writeScaled(uint8_t r, uint8_t g, uint8_t b, float f);
    bool frameDue(uint32_t now);
    void renderPulse(uint8_t r, uint8_t g, uint8_t b, uint32_t now);
    void renderBlink(uint8_t r, uint8_t g, uint8_t b, uint32_t now);
};
