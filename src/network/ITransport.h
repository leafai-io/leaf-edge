#pragma once

#include <Arduino.h>
#include <functional>

// ── ITransport ────────────────────────────────────────────────────────────────
//
// Operational transport abstraction — the bidirectional channel between the
// device and the cloud/backend.
//
// Implementations:
//   MQTTTransport  — WiFi + MQTT broker (current)
//   LoRaTransport  — LoRa/LoRaWAN radio (future)
//   BLETransport   — BLE (future)
//
// LeafEdge holds one ITransport* and calls only these methods.
// Transport-specific configuration (broker address, LoRa frequency, etc.)
// lives in the concrete class and is set before the pointer is handed over.

class ITransport {
public:
    virtual ~ITransport() = default;

    // Attempt to establish the transport link.
    // Returns true if connected, false if the attempt failed.
    // Background reconnect is the transport's responsibility (via update()).
    virtual bool connect()    = 0;
    virtual void disconnect() = 0;
    virtual bool isConnected() const = 0;

    // Must be called from the main loop. Drives reconnect logic and inbound
    // message delivery (fires onMessage_ callback).
    virtual void update() = 0;

    // Publish a message on a named channel (topic for MQTT, equivalent for
    // other transports). Returns false if not connected or delivery failed.
    virtual bool publish(const String& topic, const String& payload) = 0;

    // Register this device's inbound channel.
    // For MQTT  : subscribes to lai/devices/{deviceId}/command
    // For LoRa  : configures the device address / receive slot
    // Called by LeafEdge inside the onConnected_ callback.
    virtual void setupDeviceChannel(const String& deviceId) = 0;

    // ── Callbacks ─────────────────────────────────────────────────────────────
    // Concrete implementations call these when the corresponding event occurs.

    void setConnectedCallback   (std::function<void()> cb)                              { onConnected_    = cb; }
    void setDisconnectedCallback(std::function<void()> cb)                              { onDisconnected_ = cb; }
    void setMessageCallback     (std::function<void(const String&, const String&)> cb)  { onMessage_      = cb; }

protected:
    std::function<void()>                             onConnected_;
    std::function<void()>                             onDisconnected_;
    std::function<void(const String&, const String&)> onMessage_;
};
