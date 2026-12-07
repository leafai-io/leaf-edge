#include "SetupHandler.h"

SetupHandler::SetupHandler(RuntimeConfig* config, Logger* logger)
    : config_(config), logger_(logger) {}

SetupHandler::~SetupHandler() {
    for (auto* m : modules_) delete m;
}

void SetupHandler::registerModule(ISetupModule* module) {
    modules_.push_back(module);
}

SetupResult SetupHandler::dispatchJSON(const char* cmd, JsonObjectConst params) {
    for (auto* m : modules_) {
        if (m->canHandle(cmd)) return m->handleJSON(cmd, params);
    }
    return {false, "Unknown command: " + String(cmd)};
}

SetupResult SetupHandler::dispatchText(const char* cmd, const String& args) {
    for (auto* m : modules_) {
        if (m->canHandle(cmd)) return m->handleText(cmd, args);
    }
    return {false, "Unknown command: " + String(cmd)};
}

DeviceInfo SetupHandler::getDeviceInfo() const {
    return {config_->getDeviceName(), config_->getSerialNumber()};
}

SetupResult SetupHandler::handleDone() {
    for (auto* m : modules_) {
        if (m->isRequired() && !m->isConfigured())
            return {false, m->unconfiguredMsg()};
    }
    if (!config_->save()) return {false, "Save failed"};
    return {true, "Saved. Rebooting."};
}

void SetupHandler::reboot() {
    delay(300);
    if (platform_) platform_->restart();
}
