#include "RuntimeConfig.h"
#include <Preferences.h>
#include "../../config.h"

static String logLevelStr(LogLevel l) {
    switch (l) {
        case LogLevel::TRACE:   return "TRACE";
        case LogLevel::DEBUG:   return "DEBUG";
        case LogLevel::INFO:    return "INFO";
        case LogLevel::WARNING: return "WARNING";
        case LogLevel::ERROR:   return "ERROR";
        case LogLevel::FATAL:   return "FATAL";
        default:                return "INFO";
    }
}

static LogLevel strLogLevel(const String& s) {
    String u = s; u.toUpperCase();
    if (u == "TRACE")                  return LogLevel::TRACE;
    if (u == "DEBUG")                  return LogLevel::DEBUG;
    if (u == "INFO")                   return LogLevel::INFO;
    if (u == "WARNING" || u == "WARN") return LogLevel::WARNING;
    if (u == "ERROR")                  return LogLevel::ERROR;
    if (u == "FATAL")                  return LogLevel::FATAL;
    return LogLevel::INFO;
}

// ── RuntimeConfig ────────────────────────────────────────────────────────────

RuntimeConfig::RuntimeConfig() : doc_(NVS_MAX_CONFIG_SIZE), loaded_(false), dirty_(false) {
    mutex_ = xSemaphoreCreateRecursiveMutex();
    setDefaults();
}

RuntimeConfig::~RuntimeConfig() {
    vSemaphoreDelete(mutex_);
}

bool RuntimeConfig::load() {
    Lock lock(mutex_);
    if (!loadFromNVS()) {
        setDefaults();
    }
    loadSerialFromFactory();
    doc_["device"]["version"] = FIRMWARE_VERSION;
    loaded_ = true;
    dirty_  = false;
    return validate();
}

bool RuntimeConfig::save() {
    Lock lock(mutex_);
    if (!saveToNVS()) return false;
    dirty_ = false;
    return true;
}

void RuntimeConfig::resetToDefaults() {
    Lock lock(mutex_);
    setDefaults();
    dirty_ = true;
}

bool RuntimeConfig::validate() const {
    Lock lock(mutex_);
    return getSerialNumber().length() > 0 && getSerialNumber() != "UNKNOWN";
}

// ── Device ───────────────────────────────────────────────────────────────────

String RuntimeConfig::getDeviceName() const {
    Lock lock(mutex_);
    return doc_["device"]["name"] | defaultDeviceName();
}
String RuntimeConfig::getSerialNumber() const {
    Lock lock(mutex_);
    return doc_["device"]["serial"] | "UNKNOWN";
}
void RuntimeConfig::setDeviceName(const String& name) {
    Lock lock(mutex_);
    doc_["device"]["name"] = name; dirty_ = true;
}
void RuntimeConfig::setSerialNumber(const String& sn) {
    Lock lock(mutex_);
    doc_["device"]["serial"] = sn; dirty_ = true;
}

// ── WiFi ─────────────────────────────────────────────────────────────────────

String RuntimeConfig::getWiFiSSID() const     { Lock lock(mutex_); return doc_["wifi"]["ssid"]     | ""; }
String RuntimeConfig::getWiFiPassword() const  { Lock lock(mutex_); return doc_["wifi"]["password"] | ""; }
bool   RuntimeConfig::hasWiFiCredentials() const {
    Lock lock(mutex_);
    return !getWiFiSSID().isEmpty() && !getWiFiPassword().isEmpty();
}
void RuntimeConfig::setWiFiCredentials(const String& ssid, const String& password) {
    Lock lock(mutex_);
    doc_["wifi"]["ssid"]     = ssid;
    doc_["wifi"]["password"] = password;
    dirty_ = true;
}

// ── MQTT ─────────────────────────────────────────────────────────────────────

String RuntimeConfig::getMQTTServer() const   { Lock lock(mutex_); return doc_["mqtt"]["server"]   | ""; }
int    RuntimeConfig::getMQTTPort() const     { Lock lock(mutex_); return doc_["mqtt"]["port"]     | MQTT_DEFAULT_PORT; }
String RuntimeConfig::getMQTTUsername() const { Lock lock(mutex_); return doc_["mqtt"]["username"] | ""; }
String RuntimeConfig::getMQTTPassword() const { Lock lock(mutex_); return doc_["mqtt"]["password"] | ""; }
bool   RuntimeConfig::getMQTTUseTls() const   { Lock lock(mutex_); return doc_["mqtt"]["tls"]      | false; }

bool RuntimeConfig::hasMQTTCredentials() const {
    Lock lock(mutex_);
    return !getMQTTServer().isEmpty()
        && !getMQTTUsername().isEmpty()
        && !getMQTTPassword().isEmpty();
}

void RuntimeConfig::setMQTTCredentials(const String& server, int port,
                                        const String& user, const String& pass,
                                        bool useTls) {
    Lock lock(mutex_);
    doc_["mqtt"]["server"]   = server;
    doc_["mqtt"]["port"]     = port;
    doc_["mqtt"]["username"] = user;
    doc_["mqtt"]["password"] = pass;
    doc_["mqtt"]["tls"]      = useTls;
    dirty_ = true;
}

// ── System ───────────────────────────────────────────────────────────────────

LogLevel RuntimeConfig::getLogLevel() const {
    Lock lock(mutex_);
    return strLogLevel(doc_["system"]["log_level"] | "INFO");
}
uint32_t RuntimeConfig::getHeartbeatInterval() const {
    Lock lock(mutex_);
    return doc_["system"]["heartbeat_ms"] | (uint32_t)HEARTBEAT_INTERVAL;
}
void RuntimeConfig::setLogLevel(LogLevel level) {
    Lock lock(mutex_);
    doc_["system"]["log_level"] = logLevelStr(level);
    dirty_ = true;
}

// ── Hardware pins ─────────────────────────────────────────────────────────────

bool RuntimeConfig::hasSystemPins() const {
    Lock lock(mutex_);
    return doc_["hardware"]["pins"].size() > 0;
}

int RuntimeConfig::getSystemPin(const String& key, int defaultValue) const {
    Lock lock(mutex_);
    if (!doc_["hardware"]["pins"].containsKey(key)) return defaultValue;
    return doc_["hardware"]["pins"][key] | defaultValue;
}

void RuntimeConfig::setSystemPins(JsonObjectConst pins) {
    Lock lock(mutex_);
    doc_["hardware"].createNestedObject("pins");
    for (JsonPairConst kv : pins) {
        doc_["hardware"]["pins"][kv.key()] = kv.value();
    }
    dirty_ = true;
}

// ── MQTT topic helpers ────────────────────────────────────────────────────────

String RuntimeConfig::topicCommand() const {
    Lock lock(mutex_);
    return String(MQTT_TOPIC_PREFIX) + getSerialNumber() + String(MQTT_TOPIC_COMMAND);
}
String RuntimeConfig::topicResponse() const {
    Lock lock(mutex_);
    return String(MQTT_TOPIC_PREFIX) + getSerialNumber() + String(MQTT_TOPIC_RESPONSE);
}
String RuntimeConfig::topicHeartbeat() const {
    Lock lock(mutex_);
    return String(MQTT_TOPIC_PREFIX) + getSerialNumber() + String(MQTT_TOPIC_HEARTBEAT);
}
String RuntimeConfig::topicData() const {
    Lock lock(mutex_);
    return String(MQTT_TOPIC_PREFIX) + getSerialNumber() + String(MQTT_TOPIC_DATA);
}
String RuntimeConfig::topicOta() const {
    Lock lock(mutex_);
    return String(MQTT_TOPIC_PREFIX) + getSerialNumber() + String(MQTT_TOPIC_OTA);
}

// ── Factory mode ─────────────────────────────────────────────────────────────

bool RuntimeConfig::isFactoryMode() const {
    Lock lock(mutex_);
    return !validate() || !hasMQTTCredentials();
}

// ── Private ───────────────────────────────────────────────────────────────────
// Not locked individually — only ever called from a public method above that
// already holds mutex_ (recursive, so nested calls within this class are safe).

void RuntimeConfig::setDefaults() {
    doc_.clear();
    doc_["device"]["name"]    = defaultDeviceName();
    doc_["device"]["serial"]  = "UNKNOWN";
    doc_["device"]["type"]    = DEVICE_TYPE;
    doc_["device"]["version"] = FIRMWARE_VERSION;

    doc_["wifi"]["ssid"]     = "";
    doc_["wifi"]["password"] = "";

    doc_["mqtt"]["server"]   = "";
    doc_["mqtt"]["port"]     = MQTT_DEFAULT_PORT;
    doc_["mqtt"]["username"] = "";
    doc_["mqtt"]["password"] = "";
    doc_["mqtt"]["tls"]      = false;

    doc_["system"]["log_level"]     = "DEBUG";
    doc_["system"]["heartbeat_ms"]  = HEARTBEAT_INTERVAL;

    dirty_ = true;
}

bool RuntimeConfig::loadFromNVS() {
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, true)) return false;
    String json = p.getString(NVS_KEY_CONFIG, "");
    p.end();
    if (json.isEmpty()) return false;
    return deserializeJson(doc_, json) == DeserializationError::Ok;
}

bool RuntimeConfig::saveToNVS() {
    String json;
    serializeJson(doc_, json);
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return false;
    bool ok = p.putString(NVS_KEY_CONFIG, json);
    p.end();
    return ok;
}

void RuntimeConfig::loadSerialFromFactory() {
    Preferences p;
    if (!p.begin("factory", true)) return;
    String sn = p.getString("serial_number", "");
    p.end();
    if (!sn.isEmpty()) doc_["device"]["serial"] = sn;
}

void RuntimeConfig::saveSerialToFactory(const String& sn) {
    Lock lock(mutex_);
    Preferences p;
    if (p.begin("factory", false)) {
        p.putString("serial_number", sn);
        p.end();
    }
    doc_["device"]["serial"] = sn;
    dirty_ = true;
}

String RuntimeConfig::defaultDeviceName() const {
    uint64_t id = ESP.getEfuseMac();
    return "LeafEdge-" + String((uint32_t)(id >> 32), HEX) + String((uint32_t)id, HEX);
}
