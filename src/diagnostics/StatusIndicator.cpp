#include "StatusIndicator.h"
#include <math.h>

// Animation timing (ms)
static const uint32_t FRAME_MS   = 25;    // ~40 fps for animated states
static const uint32_t ONESHOT_MS = 1400;  // single connect "breath"
static const uint32_t PULSE_MS   = 2400;  // continuous breathing period
static const uint32_t BLINK_MS   = 800;   // error blink period

void StatusIndicator::begin(IStatusLed* led) {
    led_ = led;
    dirty_ = true;
}

void StatusIndicator::setStatus(LEDStatus s) {
    if (s == base_) return;
    base_  = s;
    dirty_ = true;
}

void StatusIndicator::breatheOnce(uint8_t r, uint8_t g, uint8_t b) {
    osR_ = r; osG_ = g; osB_ = b;
    oneShotActive_ = true;
    oneShotStart_  = millis();
}

void StatusIndicator::update() {
    if (!led_) return;
    uint32_t now = millis();

    // ── One-shot breath overlay ─────────────────────────────────────────────
    if (oneShotActive_) {
        uint32_t elapsed = now - oneShotStart_;
        if (elapsed >= ONESHOT_MS) {
            oneShotActive_ = false;
            dirty_ = true;              // fall through to re-apply base state
        } else {
            if (frameDue(now)) {
                float phase = (float)elapsed / (float)ONESHOT_MS;
                writeScaled(osR_, osG_, osB_, sinf(PI * phase));
            }
            return;
        }
    }

    // ── Continuously animated base states ───────────────────────────────────
    switch (base_) {
        case LEDStatus::WIFI_CONNECTING:  renderPulse(64, 16, 0, now);  return;  // orange breathing
        case LEDStatus::NO_PROGRAM:       renderPulse(24, 24, 24, now); return;  // dim white breathing
        case LEDStatus::ERROR:            renderBlink(80, 0, 0, now);   return;  // red blink
        case LEDStatus::OTA_UPDATING:     renderPulse(0, 32, 64, now);  return;  // cyan breathing
        default: break;
    }

    // ── Static base states (write once on change) ───────────────────────────
    if (!dirty_) return;
    dirty_ = false;
    switch (base_) {
        case LEDStatus::BOOTING:        writeSolid(0, 0, 32); break;  // dim blue
        case LEDStatus::WIFI_CONNECTED: writeSolid(0, 64, 0); break;  // green
        case LEDStatus::OFF:
        case LEDStatus::RUNNING:
        default:                        writeSolid(0, 0, 0);  break;  // off = idle / all good
    }
}

// ── Helpers ─────────────────────────────────────────────────────────────────

bool StatusIndicator::frameDue(uint32_t now) {
    if (now - lastFrame_ < FRAME_MS) return false;
    lastFrame_ = now;
    return true;
}

void StatusIndicator::renderPulse(uint8_t r, uint8_t g, uint8_t b, uint32_t now) {
    if (!frameDue(now)) return;
    float phase = (float)(now % PULSE_MS) / (float)PULSE_MS;
    float f = 0.5f * (1.0f - cosf(TWO_PI * phase));  // smooth 0→1→0
    writeScaled(r, g, b, f);
}

void StatusIndicator::renderBlink(uint8_t r, uint8_t g, uint8_t b, uint32_t now) {
    if (!frameDue(now)) return;
    bool on = (now % BLINK_MS) < (BLINK_MS / 2);
    writeScaled(r, g, b, on ? 1.0f : 0.0f);
}

void StatusIndicator::writeSolid(uint8_t r, uint8_t g, uint8_t b) {
    led_->setColor(r, g, b);
}

void StatusIndicator::writeScaled(uint8_t r, uint8_t g, uint8_t b, float f) {
    if (f < 0.0f) f = 0.0f;
    if (f > 1.0f) f = 1.0f;
    led_->setColor((uint8_t)(r * f + 0.5f),
                   (uint8_t)(g * f + 0.5f),
                   (uint8_t)(b * f + 0.5f));
}
