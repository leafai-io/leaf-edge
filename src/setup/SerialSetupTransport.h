#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include "ISetupTransport.h"
#include "SetupHandler.h"

// ── SerialSetupTransport ──────────────────────────────────────────────────────
//
// Serial channel for factory provisioning. Pure I/O — no command logic here.
// Reads bytes, dispatches to SetupHandler, writes responses.
//
// "info", "done", "help" are transport-level meta-commands.
// All other commands are routed to whichever ISetupModule handles them.
//
// Two modes — selected at compile time via SERIAL_SETUP_JSON:
//   0  Human mode  — banner, local echo, prompt, readable text responses
//   1  Tool mode   — no echo, JSON line in / JSON line out

class SerialSetupTransport : public ISetupTransport {
public:
    explicit SerialSetupTransport(SetupHandler* handler);
    void run() override;

private:
    SetupHandler* handler_;
    String        inputBuffer_;

    // ── Human mode ────────────────────────────────────────────────────────────
    void runHuman();
    void printBanner();
    void printInfo();
    void printHelp();
    void processLine(const String& line);
    String token    (const String& s, int idx)  const;
    String remainder(const String& s, int skip) const;
    // Security-Hardening (Analyse-Session 2026-09-28, Fund #10): der lokale
    // Zeichen-Echo unten (siehe .cpp runHuman()) würde sonst ein von Hand
    // eingetipptes "setwifi <ssid> <password>"/"setmqtt(s) <server> <port>
    // <user> <password>" zeichenweise im Klartext auf die serielle Konsole
    // spiegeln. bufferSoFar ist die Zeile VOR dem gerade eingegebenen
    // Zeichen — reicht, um anhand von Kommandowort + Anzahl bereits
    // getippter Leerzeichen zu erkennen, ob das NÄCHSTE Zeichen ins
    // Passwort-Feld fällt (setwifi: ab dem 2. Leerzeichen, setmqtt(s): ab
    // dem 4., siehe jeweiliges *SetupModule::handleText()-Argument-Layout).
    bool isPasswordChar(const String& bufferSoFar) const;

    // ── Tool / JSON mode ──────────────────────────────────────────────────────
    void runJSON();
    void processJSONLine(const String& line);
    void sendInfoJSON();
    void sendJSON(bool ok, const String& msg);
};
