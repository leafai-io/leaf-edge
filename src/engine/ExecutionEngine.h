#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "../EdgeTypes.h"
#include "../diagnostics/Logger.h"
#include "ExecContext.h"
#include "IOpDriver.h"

// ── Schedule entry ────────────────────────────────────────────────────────────

struct ScheduleEntry {
    String   routine;
    uint32_t intervalMs;   // 0 = time-triggered
    String   triggerTime;  // "HH:MM" or empty if interval-based
    int32_t  timezone;     // UTC offset in seconds (e.g. 3600 = CET)
    // ms after registration before the FIRST execution (interval-triggered
    // entries only; unused/0 for time-triggered ones). Defaults to intervalMs
    // when not present in the incoming JSON — see loadProgram() — which
    // reproduces the pre-existing "wait a full interval before first run"
    // behavior. Lets two independent schedule entries with the same intervalMs
    // (e.g. a duty cycle's on/off pair) fire at a fixed relative phase instead
    // of both counting from the same registration instant and colliding
    // whenever one interval is a multiple of the other.
    uint32_t offsetMs;
};

// ── ExecutionEngine ───────────────────────────────────────────────────────────
//
// Pure orchestrator: loads programs, manages the driver registry, and dispatches
// ops to the correct IOpDriver. Hardware knowledge lives exclusively in drivers.
//
// Logic ops handled internally (no hardware):
//   WAIT, IF, PUBLISH, SEND, PARSE_BYTES, PARSE_SDI12
//
// Hardware ops routed to registered drivers:
//   UART_WRITE/READ/POLL  → UARTDriver
//   I2C_WRITE/READ        → I2CDriver
//   SDI12_CMD             → SDI12Driver
//   PWM_WRITE             → PWMDriver
//   DAC_WRITE             → DACDriver
//   READ_ADC              → ADCDriver
//   SET_PIN               → GPIODriver
//   READ_PULSE_COUNT      → PulseCounterDriver
//   ONEWIRE_READ/SEARCH   → OneWireDriver

class ExecutionEngine {
public:
    ExecutionEngine();
    ~ExecutionEngine();

    void setLogger(Logger* logger) { logger_ = logger; }

    // Register a hardware driver. Engine takes ownership and deletes on destruction.
    void registerDriver(IOpDriver* driver);

    // Load a program document (must contain "routines" + "schedule").
    bool loadProgram(const DynamicJsonDocument& doc);

    // Execute a named routine synchronously.
    bool executeRoutine(const String& name);

    // Execute an inline op array immediately (runtime:exec).
    bool executeOps(JsonArrayConst ops);

    // Returned by value (not reference): schedule_ can be rewritten concurrently
    // by loadProgram() (runtime:configure, NetTask) while a caller on another
    // thread (e.g. checkTimeTasks() on the main loop) iterates it — a reference
    // would risk iterating into a reallocation mid-flight.
    std::vector<ScheduleEntry> getSchedule() const { Lock lock(engineMutex_); return schedule_; }
    bool   hasProgram()    const { return hasProgram_; }
    size_t routineCount()  const { return schedule_.size(); }

    void setPublishCallback(std::function<bool(const String&, const String&)> cb) {
        publishCb_ = cb;
    }
    void setDataTopic(const String& topic)     { dataTopic_     = topic; }
    void setResponseTopic(const String& topic) { responseTopic_ = topic; }

private:
    Logger* logger_ = nullptr;

    // programDoc_/schedule_/drivers_ (incl. the shared I2C bus reachable through
    // them) are planned to become EngineTask-exclusive — see
    // docs/freertos-migration-plan.md. Until then: as of Phase 2, runtime:exec
    // (MQTT, dispatched on NetTask) and scheduled routine:* tasks (main loop)
    // can call into this engine concurrently, so loadProgram()/executeRoutine()/
    // executeOps() take engineMutex_ for their whole duration — coarse, but
    // faithfully restores the single-caller-at-a-time semantics this class
    // always had before NetTask existed, without redesigning it as a queue.
    SemaphoreHandle_t engineMutex_;
    struct Lock {
        SemaphoreHandle_t m;
        explicit Lock(SemaphoreHandle_t mtx) : m(mtx) { xSemaphoreTake(m, portMAX_DELAY); }
        ~Lock() { xSemaphoreGive(m); }
    };
    DynamicJsonDocument programDoc_;
    bool                hasProgram_;
    std::vector<ScheduleEntry> schedule_;
    std::vector<IOpDriver*>    drivers_;

    std::function<bool(const String&, const String&)> publishCb_;
    String dataTopic_;
    String responseTopic_;

    bool dispatchOp(JsonObjectConst op, ExecContext& ctx);

    // Logic ops (no hardware — stay in engine)
    bool opWait      (JsonObjectConst op, ExecContext& ctx);
    bool opIF        (JsonObjectConst op, ExecContext& ctx);
    bool opPublish   (JsonObjectConst op, ExecContext& ctx);
    bool opSend      (JsonObjectConst op, ExecContext& ctx);
    bool opParseBytes (JsonObjectConst op, ExecContext& ctx);
    bool opParseSDI12 (JsonObjectConst op, ExecContext& ctx);

    static size_t hexStringToBytes(const String& hex, uint8_t* out, size_t maxLen);
};
