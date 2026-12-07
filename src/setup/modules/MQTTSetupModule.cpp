#include "MQTTSetupModule.h"

MQTTSetupModule::MQTTSetupModule(RuntimeConfig* config, Logger* logger)
    : config_(config), logger_(logger) {}

bool MQTTSetupModule::canHandle(const char* cmd) const {
    return strcmp(cmd, "setmqtt") == 0 || strcmp(cmd, "setmqtts") == 0;
}

SetupResult MQTTSetupModule::handleJSON(const char* cmd, JsonObjectConst params) {
    bool useTls = strcmp(cmd, "setmqtts") == 0;
    return apply(params["server"] | "", params["port"] | 0,
                 params["user"]   | "", params["pass"] | "", useTls);
}

SetupResult MQTTSetupModule::handleText(const char* cmd, const String& args) {
    bool   useTls = strcmp(cmd, "setmqtts") == 0;
    String server = textToken    (args, 0);
    int    port   = textToken    (args, 1).toInt();
    String user   = textToken    (args, 2);
    String pass   = textRemainder(args, 3);
    return apply(server, port, user, pass, useTls);
}

bool MQTTSetupModule::isConfigured() const {
    return config_->hasMQTTCredentials();
}

String MQTTSetupModule::infoValue() const {
    if (!config_->hasMQTTCredentials()) return "[not set]";
    return config_->getMQTTServer() + ":" + String(config_->getMQTTPort())
        + (config_->getMQTTUseTls() ? " [set, tls]" : " [set]");
}

SetupResult MQTTSetupModule::apply(const String& server, int port,
                                    const String& user,   const String& pass,
                                    bool useTls) {
    if (server.isEmpty() || port <= 0 || user.isEmpty() || pass.isEmpty())
        return {false, "Missing server, port, user or password"};
    config_->setMQTTCredentials(server, port, user, pass, useTls);
    logger_->debug("MQTTSetupModule", "Credentials set: " + server + (useTls ? " (tls)" : ""));
    return {true, "MQTT set: " + server + ":" + String(port) + (useTls ? " (tls)" : "")};
}
