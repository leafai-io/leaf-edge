#pragma once

#include "../ISetupModule.h"
#include "../../runtime/RuntimeConfig.h"
#include "../../diagnostics/Logger.h"

class SerialSetupModule : public ISetupModule {
public:
    SerialSetupModule(RuntimeConfig* config, Logger* logger);

    bool        canHandle  (const char* cmd)                          const override;
    SetupResult handleJSON (const char* cmd, JsonObjectConst params)        override;
    SetupResult handleText (const char* cmd, const String& args)            override;

    bool        isRequired      () const override { return true; }
    bool        isConfigured    () const override;
    const char* unconfiguredMsg () const override { return "Serial number not configured"; }
    const char* helpText        () const override { return "setserial <serial_number>"; }
    String      infoKey         () const override { return "serial"; }
    String      infoValue       () const override;

private:
    RuntimeConfig* config_;
    Logger*        logger_;

    SetupResult apply(const String& sn);
};
