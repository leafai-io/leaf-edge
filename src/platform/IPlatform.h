#pragma once

#include <stddef.h>
#include <stdint.h>

// ── IPlatform ─────────────────────────────────────────────────────────────────
//
// Chip-level system calls abstracted away from all business logic.
// Nothing outside of platform/ and LeafEdge should call ESP.*, rp2040.*, etc.
//
// Implementations:
//   ESP32Platform   — ESP32-S3 (current)
//   RP2350Platform  — Raspberry Pi RP2350 (future)
//
// Injected into:
//   SetupHandler    → reboot() after provisioning "done"
//   CommandHandler  → system:reboot, system:info / runtime:status freeHeap
//   LeafEdge        → heartbeat freeHeap
//   PowerDriver     → deepSleep(), lightSleep() (when implemented)

class IPlatform {
public:
    virtual ~IPlatform() = default;

    // Restart the MCU. Does not return.
    virtual void restart() = 0;

    // Free heap in bytes.
    virtual size_t freeHeap() const = 0;

    // Enter deep sleep for the given number of milliseconds.
    // Used by PowerDriver (DEEP_SLEEP op) — not yet implemented.
    virtual void deepSleep(uint64_t ms) = 0;
};
