#pragma once

#include <ArduinoJson.h>
#include <Arduino.h>

// Persists the runtime program (routines + schedule) in NVS.
// The program is stored as raw JSON under a dedicated NVS key,
// separate from the device config, because it can be much larger
// and is replaced independently via MQTT command.
class ProgramStore {
public:
    ProgramStore();
    ~ProgramStore();

    // Load program from NVS into internal document.
    // Returns true if a valid program was found.
    bool load();

    // Save a new program JSON string to NVS.
    bool save(const String& programJson);

    // Clear program from NVS.
    bool clear();

    bool    hasProgram() const { return hasProgram_; }

    // Reference to the loaded program document.
    const DynamicJsonDocument& getDoc() const { return doc_; }

private:
    // Planned to become EngineTask-exclusive (see docs/freertos-migration-plan.md):
    // mutated by runtime:configure/clear while executeRoutine() reads it, currently
    // safe only because both run on the same cooperative loop thread.
    DynamicJsonDocument doc_;
    bool hasProgram_;
};
