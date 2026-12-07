#include "SystemModule.h"
#include "../../config.h"
#include "../diagnostics/SerialLock.h"

void SystemModule::registerWith(CommandHandler& handler) {
    handler.registerCommand("system", "info",   [this](const JsonDocument& doc, RespondFn respond) {
        handleInfo(doc, respond);
    });
    handler.registerCommand("system", "reboot", [this](const JsonDocument& doc, RespondFn respond) {
        handleReboot(doc, respond);
    });
    handler.registerCommand("system", "configure", [this](const JsonDocument& doc, RespondFn respond) {
        handleConfigure(doc, respond);
    });
}

void SystemModule::handleInfo(const JsonDocument& doc, RespondFn respond) {
    CommandResult r(true, "OK");
    r.data["firmware"]  = FIRMWARE_VERSION;
    r.data["device"]    = DEVICE_TYPE;
    r.data["uptime_ms"] = millis();
    r.data["free_heap"] = platform_ ? platform_->freeHeap() : 0;
    respond(r);
}

void SystemModule::handleReboot(const JsonDocument& doc, RespondFn respond) {
    respond(CommandResult(true, "Rebooting"));
    delay(500);
    if (platform_) platform_->restart();
}

void SystemModule::handleConfigure(const JsonDocument& doc, RespondFn respond) {
    if (!config_) {
        respond(CommandResult(false, "Config not available"));
        return;
    }

    JsonObjectConst pins = doc["parameters"]["pins"];
    if (pins.isNull()) {
        respond(CommandResult(false, "Missing parameters.pins"));
        return;
    }

    config_->setSystemPins(pins);
    config_->save();

    serialPrintf("[SYS] configure: %d pin(s) saved to NVS\n", (int)pins.size());
    for (JsonPairConst kv : pins)
        serialPrintf("[SYS]   %s = %d\n", kv.key().c_str(), kv.value().as<int>());

    CommandResult r(true, "OK");
    r.data["pins_count"] = (int)pins.size();
    respond(r);
}
