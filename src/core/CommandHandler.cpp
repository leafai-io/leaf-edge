#include "CommandHandler.h"
#include "../../config.h"
#include "../diagnostics/SerialLock.h"

bool CommandHandler::processMessage(const String& topic, const String& payload) {
    DynamicJsonDocument doc(MQTT_BUFFER_SIZE);
    DeserializationError err = deserializeJson(doc, payload);

    if (err != DeserializationError::Ok) {
        serialPrintf("[CMD] JSON parse error: %s\n", err.c_str());
        return false;
    }

    const char* target  = doc["target"]  | "";
    const char* command = doc["command"] | "";

    if (!strlen(target) || !strlen(command)) {
        serialPrintln("[CMD] Missing 'target' or 'command'");
        return false;
    }

    String key = String(target) + ":" + String(command);
    auto it = registry_.find(key);

    if (it == registry_.end()) {
        serialPrintf("[CMD] Unknown command: %s\n", key.c_str());
        sendResponse(String(target), String(command), CommandResult(false, "Unknown command: " + key));
        return false;
    }

    String targetStr  = String(target);
    String commandStr = String(command);
    RespondFn respondFn = [this, targetStr, commandStr](const CommandResult& result) {
        sendResponse(targetStr, commandStr, result);
    };

    it->second(doc, respondFn);
    return true;
}

void CommandHandler::registerCommand(const String& target, const String& command, CommandFn handler) {
    registry_[target + ":" + command] = handler;
}

void CommandHandler::sendResponse(const String& target, const String& command, const CommandResult& result) {
    if (!responseCb_ || responseTopic_.isEmpty()) return;

    DynamicJsonDocument resp(1024);
    resp["target"]  = target;
    resp["command"] = command;
    resp["success"] = result.success;
    resp["message"] = result.message;
    resp["ts"]      = millis();

    if (!result.data.isNull()) {
        resp["data"] = result.data;
    }

    String json;
    serializeJson(resp, json);
    responseCb_(responseTopic_, json);
}
