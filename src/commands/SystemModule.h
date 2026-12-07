#pragma once

#include "../core/CommandHandler.h"
#include "../platform/IPlatform.h"
#include "../runtime/RuntimeConfig.h"

// ── SystemModule ──────────────────────────────────────────────────────────────
//
// Handles administrative system commands:
//   system:info      — returns firmware version, uptime, free heap
//   system:reboot    — sends response then restarts the device
//   system:configure — updates system pins in NVS (remote pin reconfiguration)

class SystemModule {
public:
    void setPlatform(IPlatform* platform)   { platform_ = platform; }
    void setConfig  (RuntimeConfig* config) { config_   = config;   }

    // Register all system commands with the given CommandHandler.
    void registerWith(CommandHandler& handler);

private:
    IPlatform*     platform_ = nullptr;
    RuntimeConfig* config_   = nullptr;

    void handleInfo     (const JsonDocument& doc, RespondFn respond);
    void handleReboot   (const JsonDocument& doc, RespondFn respond);
    void handleConfigure(const JsonDocument& doc, RespondFn respond);
};
