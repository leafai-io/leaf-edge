#pragma once

#include <Arduino.h>
#include <stdarg.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// ── SerialLock ────────────────────────────────────────────────────────────────
//
// Serial is a single physical UART shared by Logger (writes, called from any
// task) and SerialCommandHandler (reads on the main loop thread, writes JSON
// replies) — see docs/freertos-migration-plan.md, Phase 4. Without this, two
// concurrent Serial.println() calls from different tasks can interleave their
// bytes on the wire, garbling a log line or — worse — a JSON reply that the
// serial tool (leaf-studio) is parsing.
//
// Scope this RAII guard around a single Serial.print*() call only, never
// across a call into another function that might also take it (e.g. don't
// hold it across a call that itself logs) — the underlying mutex is a plain,
// non-recursive FreeRTOS mutex, and reads (Serial.available()/read()) don't
// need it at all since RX and TX are independent hardware paths.
class SerialLock {
public:
    SerialLock()  { xSemaphoreTake(mutex(), portMAX_DELAY); }
    ~SerialLock() { xSemaphoreGive(mutex()); }

    SerialLock(const SerialLock&)            = delete;
    SerialLock& operator=(const SerialLock&) = delete;

private:
    static SemaphoreHandle_t mutex() {
        static SemaphoreHandle_t m = xSemaphoreCreateMutex();
        return m;
    }
};

// Thread-safe drop-in replacements for the raw Serial.print*() debug/error
// calls scattered across the engine drivers and network/runtime modules —
// each of those now runs on a specific task (EngineTask, NetTask, ...) after
// the FreeRTOS migration, so an unguarded call here would still be able to
// interleave with a SerialLock-protected one elsewhere.
inline void serialPrintln(const String& s) { SerialLock lock; Serial.println(s); }
inline void serialPrintln(const char* s)   { SerialLock lock; Serial.println(s); }

inline void serialPrintf(const char* fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    SerialLock lock;
    Serial.print(buf);
}
