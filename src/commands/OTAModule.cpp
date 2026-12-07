#include "OTAModule.h"
#include <HTTPUpdate.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

void OTAModule::dispatch(std::function<void()> job) {
    if (dispatch_) dispatch_(std::move(job));
    else           job();
}

void OTAModule::registerWith(CommandHandler& handler) {
    handler.registerCommand("system", "update", [this](const JsonDocument& doc, RespondFn respond) {
        String url = doc["parameters"]["url"] | "";
        dispatch([this, url, respond]() { handleUpdate(url, respond); });
    });
}

void OTAModule::handleUpdate(const String& url, RespondFn respond) {
    if (url.isEmpty()) {
        respond(CommandResult(false, "Missing parameters.url"));
        return;
    }

    if (logger_) logger_->info("OTA", "Update requested: " + url);

    // ACK before blocking — same pattern as system:reboot
    respond(CommandResult(true, "Update starting"));
    delay(500);

    updateInProgress_.store(true, std::memory_order_relaxed);
    if (onUpdateStarted_) onUpdateStarted_();

    // A dedicated instance instead of the global `httpUpdate` singleton: its
    // default ctor hardcodes an 8000ms HTTPClient timeout with no public
    // setter, which was too tight now that NetTask polls MQTT concurrently on
    // the same core during the download (see docs/freertos-migration-plan.md,
    // Phase 2b) — that jitter alone was enough to trip 8s read timeouts.
    HTTPUpdate updater(20000);
    updater.rebootOnUpdate(false);  // we control reboot via IPlatform
    updater.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

    lastProgressPct_ = -1;
    updater.onProgress([this](int current, int total) {
        if (total <= 0) return;
        int pct = (current * 100) / total;
        // Round to nearest 10% and deduplicate — avoids flooding MQTT and Serial
        pct = (pct / 10) * 10;
        if (pct == lastProgressPct_) return;
        lastProgressPct_ = pct;
        if (logger_)    logger_->info("OTA", "Progress: " + String(pct) + "%");
        if (onProgress_) onProgress_(pct);
    });

    t_httpUpdate_return ret;

    if (url.startsWith("https://")) {
        WiFiClientSecure client;
        client.setInsecure();  // URL comes from trusted backend; cert pinning can be added later
        ret = updater.update(client, url);
    } else {
        WiFiClient client;
        ret = updater.update(client, url);
    }

    switch (ret) {
        case HTTP_UPDATE_OK:
            if (logger_) logger_->info("OTA", "Flash successful — rebooting");
            delay(200);
            if (platform_) platform_->restart();
            break;

        case HTTP_UPDATE_NO_UPDATES:
            if (logger_) logger_->warning("OTA", "Server reported no updates available");
            updateInProgress_.store(false, std::memory_order_relaxed);
            break;

        case HTTP_UPDATE_FAILED:
        default: {
            String errMsg = updater.getLastErrorString();
            if (logger_) logger_->error("OTA", "Update failed: " + errMsg);
            updateInProgress_.store(false, std::memory_order_relaxed);
            if (onError_) onError_(errMsg);
            break;
        }
    }
}
