#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <functional>
#include "../runtime/RuntimeConfig.h"
#include "../diagnostics/Logger.h"

// ── SerialCommandHandler ──────────────────────────────────────────────────────
//
// Non-blocking serial command handler for runtime use.
// Reads lines from Serial without blocking the main loop.
// Supports the same SERIAL_SETUP_JSON flag as SerialSetupTransport.
//
// Commands: setwifi, info, reboot
//
// Usage:
//   serialCmd_.setOnWiFiChanged([this]() { requestWifiReconnect(); });  // hand off to NetTask, don't call connectWiFi() from here
//   serialCmd_.setOnReboot([this]()      { platform_->restart(); });
//   // in update():
//   serialCmd_.poll();

class SerialCommandHandler {
public:
    SerialCommandHandler(RuntimeConfig* config, Logger* logger);

    void poll();

    void setOnWiFiChanged(std::function<void()> cb) { onWiFiChanged_ = cb; }
    void setOnReboot(std::function<void()> cb)      { onReboot_ = cb; }

private:
    RuntimeConfig* config_;
    Logger*        logger_;
    String         buffer_;

    std::function<void()> onWiFiChanged_;
    std::function<void()> onReboot_;

    void processLine(const String& line);
    void replyOk(const String& msg);
    void replyErr(const String& msg);
};
