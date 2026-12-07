#include "WiFiSetupModule.h"

WiFiSetupModule::WiFiSetupModule(RuntimeConfig* config, Logger* logger)
    : config_(config), logger_(logger) {}

bool WiFiSetupModule::canHandle(const char* cmd) const {
    return strcmp(cmd, "setwifi") == 0;
}

SetupResult WiFiSetupModule::handleJSON(const char*, JsonObjectConst params) {
    return apply(params["ssid"] | "", params["pass"] | "");
}

SetupResult WiFiSetupModule::handleText(const char*, const String& args) {
    int sp = args.indexOf(' ');
    if (sp < 0) return {false, "Usage: setwifi <ssid> <password>"};
    return apply(args.substring(0, sp), args.substring(sp + 1));
}

bool WiFiSetupModule::isConfigured() const {
    return config_->hasWiFiCredentials();
}

String WiFiSetupModule::infoValue() const {
    return config_->hasWiFiCredentials()
        ? config_->getWiFiSSID() + " [set]"
        : "[not set]";
}

SetupResult WiFiSetupModule::apply(const String& ssid, const String& pass) {
    if (ssid.isEmpty() || pass.isEmpty())
        return {false, "Missing ssid or password"};
    config_->setWiFiCredentials(ssid, pass);
    logger_->debug("WiFiSetupModule", "Credentials set: " + ssid);
    return {true, "WiFi set: " + ssid};
}
