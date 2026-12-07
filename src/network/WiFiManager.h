#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <functional>
#include "../EdgeTypes.h"

class WiFiManager {
public:
    WiFiManager();
    ~WiFiManager();

    bool initialize();
    bool connect(const String& ssid, const String& password);
    bool connect();
    void disconnect();

    bool isConnected() const;

    void setCredentials(const String& ssid, const String& password);
    bool hasCredentials() const;

    void setOnConnectedCallback(std::function<void()> cb) { onConnected_ = cb; }

    NetworkStatus getStatus() const { return status_; }
    String getIPAddress() const;
    String getGatewayIP() const;
    String getSubnetMask() const;
    int32_t getRSSI() const;

    void update();

private:
    NetworkStatus status_;
    String ssid_;
    String password_;
    uint8_t maxRetries_;
    std::function<void()> onConnected_;

    bool attemptConnection();
    void setStatus(NetworkStatus s);
};
