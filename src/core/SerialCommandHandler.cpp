#include "SerialCommandHandler.h"
#include "../diagnostics/SerialLock.h"

SerialCommandHandler::SerialCommandHandler(RuntimeConfig* config, Logger* logger)
    : config_(config), logger_(logger) {}

// ── poll ──────────────────────────────────────────────────────────────────────

void SerialCommandHandler::poll() {
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            buffer_.trim();
            if (!buffer_.isEmpty()) processLine(buffer_);
            buffer_ = "";
        } else {
            buffer_ += c;
        }
    }
}

// ── JSON ──────────────────────────────────────────────────────────────────────
// Always JSON — this handler is a tool interface (leaf-studio), not a terminal.

void SerialCommandHandler::processLine(const String& line) {
    StaticJsonDocument<256> doc;
    if (deserializeJson(doc, line) != DeserializationError::Ok) {
        replyErr("JSON parse error");
        return;
    }

    const char* cmd = doc["cmd"] | "";

    if (strcmp(cmd, "setwifi") == 0) {
        String ssid = doc["ssid"] | "";
        String pass = doc["pass"] | "";
        if (ssid.isEmpty() || pass.isEmpty()) { replyErr("Missing ssid or pass"); return; }
        config_->setWiFiCredentials(ssid, pass);
        config_->save();
        logger_->info("SerialCmd", "WiFi credentials updated: " + ssid);
        replyOk("WiFi set: " + ssid);
        if (onWiFiChanged_) onWiFiChanged_();

    } else if (strcmp(cmd, "info") == 0) {
        String msg = "ssid=" + (config_->hasWiFiCredentials() ? config_->getWiFiSSID() : String("[not set]"));
        replyOk(msg);

    } else if (strcmp(cmd, "reboot") == 0) {
        replyOk("Rebooting");
        delay(100);
        if (onReboot_) onReboot_();

    } else {
        replyErr(String("Unknown command: ") + cmd);
    }
}

// ── Reply helpers ─────────────────────────────────────────────────────────────

void SerialCommandHandler::replyOk(const String& msg) {
    StaticJsonDocument<128> doc;
    doc["ok"]  = true;
    doc["msg"] = msg;
    String out;
    serializeJson(doc, out);
    SerialLock lock;
    Serial.println(out);
}

void SerialCommandHandler::replyErr(const String& msg) {
    StaticJsonDocument<128> doc;
    doc["ok"]  = false;
    doc["msg"] = msg;
    String out;
    serializeJson(doc, out);
    SerialLock lock;
    Serial.println(out);
}
