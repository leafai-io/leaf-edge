#include "WiFiManager.h"
#include "../../config.h"

WiFiManager::WiFiManager()
    : status_(NetworkStatus::DISCONNECTED)
    , maxRetries_(WIFI_MAX_RETRY) {}

WiFiManager::~WiFiManager() { disconnect(); }

bool WiFiManager::initialize() {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    setStatus(NetworkStatus::DISCONNECTED);
    return true;
}

bool WiFiManager::connect(const String& ssid, const String& password) {
    ssid_     = ssid;
    password_ = password;
    return connect();
}

bool WiFiManager::connect() {
    if (!hasCredentials()) return false;

    setStatus(NetworkStatus::WIFI_CONNECTING);

    for (uint8_t attempt = 0; attempt < maxRetries_; attempt++) {
        if (attemptConnection()) {
            setStatus(NetworkStatus::WIFI_CONNECTED);
            if (onConnected_) onConnected_();
            return true;
        }
        if (attempt + 1 < maxRetries_) delay(WIFI_RETRY_DELAY);
    }

    setStatus(NetworkStatus::WIFI_FAILED);
    return false;
}

void WiFiManager::disconnect() {
    WiFi.disconnect(true);
    setStatus(NetworkStatus::DISCONNECTED);
}

bool WiFiManager::isConnected() const {
    return WiFi.status() == WL_CONNECTED && status_ == NetworkStatus::WIFI_CONNECTED;
}

void WiFiManager::setCredentials(const String& ssid, const String& password) {
    ssid_     = ssid;
    password_ = password;
}

bool WiFiManager::hasCredentials() const {
    return !ssid_.isEmpty() && !password_.isEmpty();
}

String WiFiManager::getIPAddress() const {
    return isConnected() ? WiFi.localIP().toString() : "";
}

String WiFiManager::getGatewayIP() const {
    return isConnected() ? WiFi.gatewayIP().toString() : "";
}

String WiFiManager::getSubnetMask() const {
    return isConnected() ? WiFi.subnetMask().toString() : "";
}

int32_t WiFiManager::getRSSI() const {
    return isConnected() ? WiFi.RSSI() : 0;
}

void WiFiManager::update() {
    if (status_ == NetworkStatus::WIFI_CONNECTED && WiFi.status() != WL_CONNECTED) {
        setStatus(NetworkStatus::DISCONNECTED);
    }
}

bool WiFiManager::attemptConnection() {
    WiFi.begin(ssid_.c_str(), password_.c_str());
    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < NETWORK_TIMEOUT) {
        delay(100);
    }
    return WiFi.status() == WL_CONNECTED;
}

void WiFiManager::setStatus(NetworkStatus s) {
    status_ = s;
}
