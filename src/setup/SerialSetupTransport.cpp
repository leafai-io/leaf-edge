#include "SerialSetupTransport.h"
#include "../../config.h"

SerialSetupTransport::SerialSetupTransport(SetupHandler* handler)
    : handler_(handler) {}

// ── Entry point ───────────────────────────────────────────────────────────────

void SerialSetupTransport::run() {
#if SERIAL_SETUP_JSON
    runJSON();
#else
    runHuman();
#endif
}

// ═════════════════════════════════════════════════════════════════════════════
// HUMAN MODE  (SERIAL_SETUP_JSON=0)
// ═════════════════════════════════════════════════════════════════════════════

void SerialSetupTransport::runHuman() {
    printBanner();
    printInfo();
    printHelp();
    Serial.print("\n> ");

    while (true) {
        while (Serial.available()) {
            char c = (char)Serial.read();
            if (c == '\r') continue;
            if (c == '\n') {
                inputBuffer_.trim();
                if (!inputBuffer_.isEmpty()) processLine(inputBuffer_);
                inputBuffer_ = "";
                Serial.print("\n> ");
            } else {
                Serial.print(isPasswordChar(inputBuffer_) ? '*' : c);
                inputBuffer_ += c;
            }
        }
        delay(10);
    }
}

bool SerialSetupTransport::isPasswordChar(const String& bufferSoFar) const {
    int firstSpace = bufferSoFar.indexOf(' ');
    if (firstSpace < 0) return false;  // still typing the command word itself

    String cmd = bufferSoFar.substring(0, firstSpace);
    cmd.toLowerCase();
    if (cmd != "setwifi" && cmd != "setmqtt" && cmd != "setmqtts") return false;

    int spaces = 0;
    for (unsigned int i = 0; i < bufferSoFar.length(); i++) {
        if (bufferSoFar[i] == ' ') spaces++;
    }
    // "setwifi <ssid> <password>"                    → password starts after the 2nd space
    // "setmqtt(s) <server> <port> <user> <password>" → password starts after the 4th space
    return cmd == "setwifi" ? spaces >= 2 : spaces >= 4;
}

void SerialSetupTransport::printBanner() {
    Serial.println();
    Serial.println("╔══════════════════════════════════════════╗");
    Serial.println("║   Leaf Edge — Factory Setup              ║");
    Serial.println("║   v" FIRMWARE_VERSION "                              ║");
    Serial.println("╚══════════════════════════════════════════╝");
}

void SerialSetupTransport::printInfo() {
    DeviceInfo di = handler_->getDeviceInfo();
    Serial.println("\n── Current Configuration ──────────────────");
    Serial.println("  Device : " + di.deviceName);
    for (auto* m : handler_->getModules()) {
        String key = m->infoKey();
        key[0] = toupper((unsigned char)key[0]);
        Serial.println("  " + key + "    : " + m->infoValue());
    }
    Serial.println("───────────────────────────────────────────");
}

void SerialSetupTransport::printHelp() {
    Serial.println("\nCommands:");
    Serial.println("  info");
    for (auto* m : handler_->getModules()) {
        Serial.println("  " + String(m->helpText()));
    }
    Serial.println("  done      (save & reboot)");
    Serial.println("  help");
}

void SerialSetupTransport::processLine(const String& line) {
    String cmd = token(line, 0);
    cmd.toLowerCase();

    if (cmd == "info") {
        printInfo();
    } else if (cmd == "done") {
        SetupResult res = handler_->handleDone();
        if (!res.ok) { Serial.println("Error: " + res.msg); return; }
        printInfo();
        Serial.println("\n" + res.msg);
        handler_->reboot();
    } else if (cmd == "help" || cmd == "?") {
        printHelp();
    } else {
        SetupResult res = handler_->dispatchText(cmd.c_str(), remainder(line, 1));
        Serial.println(res.ok ? res.msg : "Error: " + res.msg);
    }
}

String SerialSetupTransport::token(const String& s, int idx) const {
    int start = 0, found = 0;
    for (int i = 0; i <= (int)s.length(); i++) {
        bool end = (i == (int)s.length() || s[i] == ' ');
        if (end && i > start) {
            if (found == idx) return s.substring(start, i);
            found++;
            start = i + 1;
        } else if (s[i] == ' ') {
            start = i + 1;
        }
    }
    return "";
}

String SerialSetupTransport::remainder(const String& s, int skip) const {
    int  found   = 0;
    bool inToken = false;
    for (int i = 0; i < (int)s.length(); i++) {
        if (s[i] != ' ' && !inToken) {
            inToken = true;
            if (found == skip) return s.substring(i);
        } else if (s[i] == ' ' && inToken) {
            inToken = false;
            found++;
        }
    }
    return "";
}

// ═════════════════════════════════════════════════════════════════════════════
// TOOL / JSON MODE  (SERIAL_SETUP_JSON=1)
// ═════════════════════════════════════════════════════════════════════════════

void SerialSetupTransport::runJSON() {
    Serial.println("{\"ready\":true}");
    while (true) {
        while (Serial.available()) {
            char c = (char)Serial.read();
            if (c == '\r') continue;
            if (c == '\n') {
                inputBuffer_.trim();
                if (!inputBuffer_.isEmpty()) processJSONLine(inputBuffer_);
                inputBuffer_ = "";
            } else {
                inputBuffer_ += c;
            }
        }
        delay(10);
    }
}

void SerialSetupTransport::processJSONLine(const String& line) {
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, line) != DeserializationError::Ok) {
        sendJSON(false, "JSON parse error");
        return;
    }

    const char* cmd = doc["cmd"] | "";

    if (strcmp(cmd, "info") == 0) {
        sendInfoJSON();
    } else if (strcmp(cmd, "done") == 0) {
        SetupResult res = handler_->handleDone();
        sendJSON(res.ok, res.msg);
        if (res.ok) handler_->reboot();
    } else {
        SetupResult res = handler_->dispatchJSON(cmd, doc.as<JsonObjectConst>());
        sendJSON(res.ok, res.msg);
    }
}

void SerialSetupTransport::sendInfoJSON() {
    StaticJsonDocument<256> resp;
    DeviceInfo di = handler_->getDeviceInfo();
    resp["ok"]     = true;
    resp["device"] = di.deviceName;
    for (auto* m : handler_->getModules()) {
        resp[m->infoKey()] = m->infoValue();
    }
    String out;
    serializeJson(resp, out);
    Serial.println(out);
}

void SerialSetupTransport::sendJSON(bool ok, const String& msg) {
    StaticJsonDocument<128> doc;
    doc["ok"]  = ok;
    doc["msg"] = msg;
    String out;
    serializeJson(doc, out);
    Serial.println(out);
}
