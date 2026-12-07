#include "HardwareSetupModule.h"

HardwareSetupModule::HardwareSetupModule(RuntimeConfig* config, Logger* logger)
    : config_(config), logger_(logger) {}

bool HardwareSetupModule::canHandle(const char* cmd) const {
    return strcmp(cmd, "sethardware") == 0;
}

SetupResult HardwareSetupModule::handleJSON(const char*, JsonObjectConst params) {
    JsonObjectConst pins = params["pins"];
    if (pins.isNull()) return {false, "Missing 'pins' object"};
    return applyJSON(pins);
}

SetupResult HardwareSetupModule::handleText(const char*, const String& args) {
    return applyText(args);
}

bool HardwareSetupModule::isConfigured() const {
    return config_->hasSystemPins();
}

String HardwareSetupModule::infoValue() const {
    if (!isConfigured()) return "[not set]";
    // Count is not directly exposed; signal presence
    return "[set]";
}

SetupResult HardwareSetupModule::applyJSON(JsonObjectConst pins) {
    if (pins.size() == 0) return {false, "pins object must not be empty"};
    for (JsonPairConst kv : pins) {
        if (!kv.value().is<int>() || kv.value().as<int>() < 0) {
            return {false, String("Pin value for '") + kv.key().c_str() + "' must be a non-negative integer"};
        }
    }
    config_->setSystemPins(pins);
    logger_->debug("HardwareSetupModule", "System pins set");
    return {true, "Hardware pins set"};
}

SetupResult HardwareSetupModule::applyText(const String& args) {
    // Parse "key=value" pairs separated by spaces
    StaticJsonDocument<512> doc;
    JsonObject pins = doc.createNestedObject("pins");

    int pos = 0;
    while (pos < (int)args.length()) {
        int spaceIdx = args.indexOf(' ', pos);
        String token = (spaceIdx == -1) ? args.substring(pos) : args.substring(pos, spaceIdx);
        pos = (spaceIdx == -1) ? args.length() : spaceIdx + 1;
        if (token.isEmpty()) continue;

        int eqIdx = token.indexOf('=');
        if (eqIdx <= 0) return {false, String("Invalid token '") + token + "' — expected key=value"};

        String key = token.substring(0, eqIdx);
        int    val = token.substring(eqIdx + 1).toInt();
        if (val < 0) return {false, String("GPIO value for '") + key + "' must be non-negative"};
        pins[key] = val;
    }

    if (pins.size() == 0) return {false, "Usage: sethardware status_led=2 boot_button=0"};
    return applyJSON(pins);
}
