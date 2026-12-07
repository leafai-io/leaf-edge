#include "SerialSetupModule.h"

SerialSetupModule::SerialSetupModule(RuntimeConfig* config, Logger* logger)
    : config_(config), logger_(logger) {}

bool SerialSetupModule::canHandle(const char* cmd) const {
    return strcmp(cmd, "setserial") == 0;
}

SetupResult SerialSetupModule::handleJSON(const char*, JsonObjectConst params) {
    return apply(params["sn"] | "");
}

SetupResult SerialSetupModule::handleText(const char*, const String& args) {
    return apply(textToken(args, 0));
}

bool SerialSetupModule::isConfigured() const {
    String sn = config_->getSerialNumber();
    return sn.length() > 0 && sn != "UNKNOWN";
}

String SerialSetupModule::infoValue() const {
    return isConfigured() ? config_->getSerialNumber() : "[not set]";
}

SetupResult SerialSetupModule::apply(const String& sn) {
    if (sn.isEmpty()) return {false, "Usage: setserial <serial_number>"};
    config_->saveSerialToFactory(sn);
    logger_->debug("SerialSetupModule", "Serial set: " + sn);
    return {true, "Serial set: " + sn};
}
