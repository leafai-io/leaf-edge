#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

struct SetupResult {
    bool   ok;
    String msg;
};

// ── ISetupModule ──────────────────────────────────────────────────────────────
//
// A self-contained provisioning unit. Each module:
//   - owns one or more setup commands ("setwifi", "setmqtt", "setcan", …)
//   - knows whether it requires configuration before the device can boot
//   - contributes one line to the info output
//
// Adding a new transport or service means adding one ISetupModule —
// SetupHandler and SerialSetupTransport need no changes.
//
// Mirrors the IOpDriver pattern: registry in SetupHandler, not hardcoded logic.

class ISetupModule {
public:
    virtual ~ISetupModule() = default;

    virtual bool        canHandle  (const char* cmd)                          const = 0;
    virtual SetupResult handleJSON (const char* cmd, JsonObjectConst params)        = 0;
    virtual SetupResult handleText (const char* cmd, const String& args)            = 0;

    // ── Validation ────────────────────────────────────────────────────────────
    virtual bool        isRequired      () const = 0;  // block "done" if not configured
    virtual bool        isConfigured    () const = 0;
    virtual const char* unconfiguredMsg () const = 0;

    // ── Discovery ─────────────────────────────────────────────────────────────
    virtual const char* helpText  () const = 0;  // e.g. "setwifi <ssid> <password>"
    virtual String      infoKey   () const = 0;  // e.g. "wifi"
    virtual String      infoValue () const = 0;  // e.g. "MySSID [set]"

protected:
    static String textToken    (const String& s, int idx);
    static String textRemainder(const String& s, int skip);
};
