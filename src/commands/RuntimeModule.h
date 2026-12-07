#pragma once

#include <functional>
#include "../core/CommandHandler.h"
#include "../engine/ExecutionEngine.h"
#include "../runtime/ProgramStore.h"

// ── RuntimeModule ─────────────────────────────────────────────────────────────
//
// Handles all runtime commands:
//   runtime:configure — load a new JSON program into the engine + NVS
//   runtime:exec      — execute an inline op array (SEND op handles the ACK)
//   runtime:status    — return current program state
//   runtime:clear     — remove program from NVS and stop scheduled routines
//
// Fires callbacks instead of directly manipulating TaskManager:
//   onProgramLoaded  → LeafEdge clears + re-registers scheduled tasks
//   onProgramCleared → LeafEdge clears scheduled tasks
//
// Depends on ExecutionEngine and ProgramStore only.

class RuntimeModule {
public:
    void setEngine(ExecutionEngine* engine) { engine_ = engine; }
    void setStore(ProgramStore* store)      { store_  = store;  }

    void setOnProgramLoaded (std::function<void()> cb) { onProgramLoaded_  = cb; }
    void setOnProgramCleared(std::function<void()> cb) { onProgramCleared_ = cb; }

    // Runs a job on EngineTask instead of wherever the MQTT message was
    // dispatched from (see docs/freertos-migration-plan.md, Phase 3) — engine_/
    // store_ are EngineTask-exclusive as of Phase 3. If unset (e.g. in tests),
    // jobs run synchronously on the calling thread.
    void setDispatcher(std::function<void(std::function<void()>)> d) { dispatch_ = d; }

    // Register all runtime commands with the given CommandHandler.
    void registerWith(CommandHandler& handler);

private:
    ExecutionEngine*       engine_ = nullptr;
    ProgramStore*          store_  = nullptr;
    std::function<void()>  onProgramLoaded_;
    std::function<void()>  onProgramCleared_;
    std::function<void(std::function<void()>)> dispatch_;

    void dispatch(std::function<void()> job);

    void handleConfigure(const JsonDocument& doc, RespondFn respond);
    void handleExec     (const JsonDocument& doc, RespondFn respond);
    void handleStatus   (const JsonDocument& doc, RespondFn respond);
    void handleClear    (const JsonDocument& doc, RespondFn respond);
};
