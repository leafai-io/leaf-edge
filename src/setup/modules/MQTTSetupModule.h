#pragma once

#include "../ISetupModule.h"
#include "../../runtime/RuntimeConfig.h"
#include "../../diagnostics/Logger.h"

class MQTTSetupModule : public ISetupModule {
public:
    MQTTSetupModule(RuntimeConfig* config, Logger* logger);

    bool        canHandle  (const char* cmd)                          const override;
    SetupResult handleJSON (const char* cmd, JsonObjectConst params)        override;
    SetupResult handleText (const char* cmd, const String& args)            override;

    bool        isRequired      () const override { return true; }
    bool        isConfigured    () const override;
    const char* unconfiguredMsg () const override { return "MQTT not configured"; }
    // Security-Hardening (Analyse-Session 2026-09-28): "setmqtts" als
    // EIGENES Kommando statt eines zusätzlichen Arguments hinter <password>
    // — textToken()/textRemainder() lesen das Passwort als "Rest des
    // Strings ab Token 3" (siehe .cpp handleText()), ein TLS-Flag DAHINTER
    // würde im Passwort landen, DAVOR die Argumentreihenfolge für alle
    // bestehenden "setmqtt"-Aufrufer (leaf-studio StepFlash.tsx, Skripte)
    // brechen. Gleiche Argumentreihenfolge, gleiche apply()-Logik, nur tls=true.
    const char* helpText        () const override { return "setmqtt <server> <port> <user> <password> (or setmqtts for TLS)"; }
    String      infoKey         () const override { return "mqtt"; }
    String      infoValue       () const override;

private:
    RuntimeConfig* config_;
    Logger*        logger_;

    SetupResult apply(const String& server, int port,
                      const String& user,   const String& pass, bool useTls);
};
