#pragma once

#include "../ISetupModule.h"
#include "../../runtime/RuntimeConfig.h"
#include "../../diagnostics/Logger.h"

class WiFiSetupModule : public ISetupModule {
public:
    WiFiSetupModule(RuntimeConfig* config, Logger* logger);

    bool        canHandle  (const char* cmd)                          const override;
    SetupResult handleJSON (const char* cmd, JsonObjectConst params)        override;
    SetupResult handleText (const char* cmd, const String& args)            override;

    bool        isRequired      () const override { return true; }
    bool        isConfigured    () const override;
    const char* unconfiguredMsg () const override { return "WiFi not configured"; }
    const char* helpText        () const override { return "setwifi <ssid> <password>"; }
    String      infoKey         () const override { return "wifi"; }
    String      infoValue       () const override;

private:
    RuntimeConfig* config_;
    Logger*        logger_;

    SetupResult apply(const String& ssid, const String& pass);
};
