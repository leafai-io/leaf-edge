#pragma once

#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include "ITransport.h"
#include "../EdgeTypes.h"

class MQTTTransport : public ITransport {
public:
    MQTTTransport();
    ~MQTTTransport() override;

    // MQTT-specific configuration — call once before connect(). useTls
    // (Security-Hardening, Analyse-Session 2026-09-28) switches PubSubClient
    // onto wifiClientSecure_ instead of the plain wifiClient_ (see .cpp) —
    // default false, so every existing caller/config (plain MQTT on 1883)
    // keeps working unchanged.
    void configure(const String& server, int port,
                   const String& username, const String& password,
                   const String& clientId = "", bool useTls = false);

    // ITransport
    bool connect()     override;
    void disconnect()  override;
    bool isConnected() const override;
    void update()      override;
    bool publish(const String& topic, const String& payload) override;
    void setupDeviceChannel(const String& deviceId) override;

    MQTTStatus getStatus() const { return status_; }

private:
    // Planned to become NetTask-exclusive (see docs/freertos-migration-plan.md):
    // PubSubClient is explicitly not thread-safe, so connect()/update()/publish()
    // must only ever be called from one task once NetTask exists.
    WiFiClient       wifiClient_;
    // Security-Hardening (Analyse-Session 2026-09-28): zweites Client-Objekt
    // statt eines gemeinsamen — PubSubClient hält nur eine Client&-Referenz
    // (setClient(), siehe .cpp configure()), WiFiClientSecure kann nicht
    // nachträglich "unsicher gemacht" werden, ein eigenes Objekt für den
    // TLS-Fall ist einfacher als ein Wrapper/Union. Ungenutzt (useTls=false)
    // kostet es kein TLS-Handshake, nur den Objekt-Speicher selbst.
    WiFiClientSecure wifiClientSecure_;
    PubSubClient     mqttClient_;
    bool             useTls_;

    String server_;
    int    port_;
    String username_;
    String password_;
    String clientId_;

    MQTTStatus    status_;
    unsigned long lastReconnectAttempt_;
    uint32_t      reconnectInterval_;
    uint8_t       consecutiveFailures_;
    bool          offlineMode_;
    unsigned long offlineModeStart_;

    bool hasValidConfig() const;
    bool attemptConnection();
    void setStatus(MQTTStatus s);
    void cleanupSocket();
    uint32_t calcReconnectInterval();

    bool subscribe(const String& topic);

    static void            staticCallback(char* topic, byte* payload, unsigned int len);
    static MQTTTransport*  instance_;
};
