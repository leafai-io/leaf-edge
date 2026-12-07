#include "RuntimeModule.h"
#include "../../config.h"

void RuntimeModule::dispatch(std::function<void()> job) {
    if (dispatch_) dispatch_(std::move(job));
    else           job();
}

// Commands below re-serialize `doc` to a String and re-parse it on EngineTask,
// rather than copying the JsonDocument across the task boundary directly —
// this is the same "heap-allocated data, ownership transferred through a
// FreeRTOS queue" pattern used for netPublishQueue_ (see docs/freertos-
// migration-plan.md), applied at the std::function/String level instead of a
// fixed struct, since a JsonDocument's own copy semantics aren't something we
// want to reason about across threads on top of everything else here.
void RuntimeModule::registerWith(CommandHandler& handler) {
    handler.registerCommand("runtime", "configure", [this](const JsonDocument& doc, RespondFn respond) {
        String json;
        serializeJson(doc, json);
        dispatch([this, json, respond]() {
            DynamicJsonDocument copy(NVS_MAX_PROGRAM_SIZE + 512);
            deserializeJson(copy, json);
            handleConfigure(copy, respond);
        });
    });
    handler.registerCommand("runtime", "exec",      [this](const JsonDocument& doc, RespondFn respond) {
        String json;
        serializeJson(doc, json);
        dispatch([this, json, respond]() {
            DynamicJsonDocument copy(MQTT_BUFFER_SIZE);
            deserializeJson(copy, json);
            handleExec(copy, respond);
        });
    });
    handler.registerCommand("runtime", "status",    [this](const JsonDocument&, RespondFn respond) {
        dispatch([this, respond]() {
            StaticJsonDocument<16> empty;
            handleStatus(empty, respond);
        });
    });
    handler.registerCommand("runtime", "clear",     [this](const JsonDocument&, RespondFn respond) {
        dispatch([this, respond]() {
            StaticJsonDocument<16> empty;
            handleClear(empty, respond);
        });
    });
}

void RuntimeModule::handleConfigure(const JsonDocument& doc, RespondFn respond) {
    if (!engine_ || !store_) {
        respond(CommandResult(false, "Engine or ProgramStore not available"));
        return;
    }
    if (!doc.containsKey("parameters")) {
        respond(CommandResult(false, "Missing 'parameters'"));
        return;
    }

    String programJson;
    serializeJson(doc["parameters"], programJson);

    if (!store_->save(programJson)) {
        respond(CommandResult(false, "Failed to save program to NVS"));
        return;
    }
    if (!engine_->loadProgram(store_->getDoc())) {
        store_->clear();
        respond(CommandResult(false, "Invalid program structure"));
        return;
    }

    if (onProgramLoaded_) onProgramLoaded_();

    CommandResult r(true, "Program loaded");
    r.data["routines"] = engine_->routineCount();
    respond(r);
}

void RuntimeModule::handleExec(const JsonDocument& doc, RespondFn respond) {
    if (!engine_) {
        respond(CommandResult(false, "Engine not available"));
        return;
    }
    if (!doc["parameters"].containsKey("ops") ||
        !doc["parameters"]["ops"].is<JsonArrayConst>()) {
        respond(CommandResult(false, "Missing 'parameters.ops' array"));
        return;
    }

    JsonArrayConst ops = doc["parameters"]["ops"].as<JsonArrayConst>();
    if (ops.size() == 0) {
        respond(CommandResult(false, "Empty ops array"));
        return;
    }

    bool ok = engine_->executeOps(ops);
    // On success: SEND op already published the response — do not call respond.
    // On failure: SEND op may not have fired — respond with error so mycel is notified.
    if (!ok) respond(CommandResult(false, "Exec failed — check serial log"));
}

void RuntimeModule::handleStatus(const JsonDocument& doc, RespondFn respond) {
    CommandResult r(true, "OK");
    r.data["has_program"] = engine_ ? engine_->hasProgram() : false;
    r.data["routines"]    = engine_ ? (int)engine_->routineCount() : 0;
    respond(r);
}

void RuntimeModule::handleClear(const JsonDocument& doc, RespondFn respond) {
    if (!store_) {
        respond(CommandResult(false, "ProgramStore not available"));
        return;
    }

    store_->clear();
    if (onProgramCleared_) onProgramCleared_();

    respond(CommandResult(true, "Program cleared"));
}
