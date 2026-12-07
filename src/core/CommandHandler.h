#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include <map>

// ── Command result ────────────────────────────────────────────────────────────

struct CommandResult {
    bool   success;
    String message;
    DynamicJsonDocument data;

    CommandResult(bool ok, const String& msg)
        : success(ok), message(msg), data(512) {}
};

// ── Handler function types ────────────────────────────────────────────────────

using RespondFn = std::function<void(const CommandResult&)>;
using CommandFn = std::function<void(const JsonDocument&, RespondFn)>;

// ── CommandHandler ────────────────────────────────────────────────────────────
//
// Pure router. Parses incoming MQTT messages and dispatches to registered
// handlers. All domain logic lives in command modules (SystemModule,
// RuntimeModule, ...).
//
// Message format:
//   { "target": "runtime", "command": "exec", "parameters": {...} }
//
// Handlers receive a RespondFn and call it when ready — or not at all
// (e.g. runtime:exec on success, where the SEND op handles the response).

class CommandHandler {
public:
    CommandHandler() = default;

    // Process an incoming MQTT message. Returns false for parse errors or
    // unknown commands (both send an error response automatically).
    bool processMessage(const String& topic, const String& payload);

    // Register a handler for target:command. Called by command modules
    // during their registerWith() call.
    void registerCommand(const String& target, const String& command, CommandFn handler);

    // MQTT publish callback and response topic — set once during initialization.
    void setResponseCallback(std::function<bool(const String&, const String&)> cb) {
        responseCb_ = cb;
    }
    void setResponseTopic(const String& topic) { responseTopic_ = topic; }

private:
    std::map<String, CommandFn> registry_;

    std::function<bool(const String&, const String&)> responseCb_;
    String responseTopic_;

    void sendResponse(const String& target, const String& command, const CommandResult& result);
};
