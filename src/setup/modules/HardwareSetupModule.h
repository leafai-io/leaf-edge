#pragma once

#include "../ISetupModule.h"
#include "../../runtime/RuntimeConfig.h"
#include "../../diagnostics/Logger.h"

// ── HardwareSetupModule ───────────────────────────────────────────────────────
//
// Provisioning module for system-level hardware pins (status_led, boot_button, …).
// Set once via Serial during flashing; updatable later via system:configure (MQTT).
//
// JSON mode:  { "cmd": "sethardware", "params": { "pins": { "status_led": 2 } } }
// Text mode:  sethardware status_led=2 boot_button=0

class HardwareSetupModule : public ISetupModule {
public:
    HardwareSetupModule(RuntimeConfig* config, Logger* logger);

    bool        canHandle  (const char* cmd)                          const override;
    SetupResult handleJSON (const char* cmd, JsonObjectConst params)        override;
    SetupResult handleText (const char* cmd, const String& args)            override;

    bool        isRequired      () const override { return false; }
    bool        isConfigured    () const override;
    const char* unconfiguredMsg () const override { return "Hardware pins not configured"; }
    const char* helpText        () const override { return "sethardware <key=gpio> ...  e.g. sethardware status_led=2 boot_button=0"; }
    String      infoKey         () const override { return "hardware"; }
    String      infoValue       () const override;

private:
    RuntimeConfig* config_;
    Logger*        logger_;

    SetupResult applyJSON(JsonObjectConst pins);
    SetupResult applyText(const String& args);
};
