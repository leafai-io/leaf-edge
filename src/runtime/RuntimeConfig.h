#pragma once

#include <ArduinoJson.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "../EdgeTypes.h"

// Persistent device & connectivity settings (NVS).
// Does NOT store sensor profiles, actuator state, or schedules —
// those live in ProgramStore as part of the runtime program.
class RuntimeConfig {
public:
    RuntimeConfig();
    ~RuntimeConfig();

    bool load();
    bool save();
    void resetToDefaults();
    bool validate() const;

    // Device
    String getDeviceName() const;
    String getSerialNumber() const;
    void   setDeviceName(const String& name);
    void   setSerialNumber(const String& sn);

    // WiFi
    String getWiFiSSID() const;
    String getWiFiPassword() const;
    bool   hasWiFiCredentials() const;
    void   setWiFiCredentials(const String& ssid, const String& password);

    // MQTT
    String getMQTTServer() const;
    int    getMQTTPort() const;
    String getMQTTUsername() const;
    String getMQTTPassword() const;
    // Security-Hardening (Analyse-Session 2026-09-28) — ob gegen den
    // gespeicherten Server/Port per TLS statt Klartext verbunden werden soll,
    // siehe MQTTTransport::configure(). Default false (siehe setDefaults())
    // — bestehende, per "setmqtt" provisionierte Geräte bleiben unverändert
    // auf Klartext, bis sie explizit per "setmqtts" umprovisioniert werden.
    bool   getMQTTUseTls() const;
    bool   hasMQTTCredentials() const;
    void   setMQTTCredentials(const String& server, int port,
                               const String& user, const String& pass,
                               bool useTls = false);

    // System
    LogLevel getLogLevel() const;
    uint32_t getHeartbeatInterval() const;
    void     setLogLevel(LogLevel level);

    // Hardware pins (system peripherals: status_led, boot_button, ...)
    bool hasSystemPins() const;
    int  getSystemPin(const String& key, int defaultValue = -1) const;
    void setSystemPins(JsonObjectConst pins);

    // MQTT topic helpers
    String topicCommand() const;
    String topicResponse() const;
    String topicHeartbeat() const;
    String topicData() const;
    String topicOta() const;

    // Factory mode: no serial OR no MQTT config
    bool isFactoryMode() const;

    // Writes serial number permanently to the factory NVS namespace.
    // Must be called by SerialSetupModule — not by normal config save.
    void saveSerialToFactory(const String& sn);

private:
    // Written from serial ("setwifi", main-loop thread) and MQTT
    // ("system:configure", NetTask as of Phase 2) call paths, read from
    // NetTask's WiFi/link-status logic — see docs/freertos-migration-plan.md.
    // mutex_ (recursive: several methods below call each other, e.g.
    // topicCommand() -> getSerialNumber()) serializes all access to doc_.
    DynamicJsonDocument doc_;
    bool loaded_;
    bool dirty_;
    mutable SemaphoreHandle_t mutex_;

    struct Lock {
        SemaphoreHandle_t m;
        explicit Lock(SemaphoreHandle_t mtx) : m(mtx) { xSemaphoreTakeRecursive(m, portMAX_DELAY); }
        ~Lock() { xSemaphoreGiveRecursive(m); }
    };

    void setDefaults();
    bool loadFromNVS();
    bool saveToNVS();
    void loadSerialFromFactory();
    String defaultDeviceName() const;
};
