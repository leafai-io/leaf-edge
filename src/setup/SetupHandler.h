#pragma once

#include <vector>
#include <ArduinoJson.h>
#include "ISetupModule.h"
#include "../runtime/RuntimeConfig.h"
#include "../diagnostics/Logger.h"
#include "../platform/IPlatform.h"

struct DeviceInfo {
    String deviceName;
    String serialNumber;
};

// ── SetupHandler ──────────────────────────────────────────────────────────────
//
// Pure dispatcher. No command logic lives here.
// Each registered ISetupModule brings its own commands, validation, and info.
//
// Usage:
//   handler.registerModule(new WiFiSetupModule(&config, &logger));
//   handler.registerModule(new MQTTSetupModule(&config, &logger));
//   handler.dispatchText("setwifi", "MyNet secret");  →  routed to WiFiSetupModule

class SetupHandler {
public:
    SetupHandler(RuntimeConfig* config, Logger* logger);
    ~SetupHandler();

    void setPlatform(IPlatform* platform) { platform_ = platform; }

    void registerModule(ISetupModule* module);
    const std::vector<ISetupModule*>& getModules() const { return modules_; }

    SetupResult dispatchJSON(const char* cmd, JsonObjectConst params);
    SetupResult dispatchText(const char* cmd, const String& args);

    DeviceInfo  getDeviceInfo() const;

    // Validates all required modules, then saves to NVS.
    // Call reboot() after the transport has sent its response.
    SetupResult handleDone();
    void        reboot();

private:
    RuntimeConfig*             config_;
    Logger*                    logger_;
    IPlatform*                 platform_ = nullptr;
    std::vector<ISetupModule*> modules_;
};
