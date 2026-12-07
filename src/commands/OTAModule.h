#pragma once

#include <Arduino.h>
#include <functional>
#include <atomic>
#include "../core/CommandHandler.h"
#include "../diagnostics/Logger.h"
#include "../platform/IPlatform.h"

// ── OTAModule ─────────────────────────────────────────────────────────────────
//
// Handles over-the-air firmware update via HTTP(S):
//   system:update — download app binary from URL and flash OTA partition
//
// Trigger: leaf-mycel sends system:update via MQTT with { "url": "..." }
// The module responds with an ACK, then starts the blocking HTTPUpdate download.
// On success: restarts via IPlatform. On failure: logs error.
//
// LED: fires onUpdateStarted_ callback so LeafEdge can set OTA_UPDATING status.
//
// Runs on its own OtaTask, not NetTask (see docs/freertos-migration-plan.md,
// Phase 2b) — handleUpdate()'s blocking httpUpdate.update() call previously
// shared a task with MQTTTransport, which meant a long download also stalled
// NetTask's own publish-queue draining and heartbeat/watchdog. setDispatcher()
// hands the job to OtaTask instead of running it wherever system:update was
// received (NetTask).

class OTAModule {
public:
    void setPlatform(IPlatform* platform) { platform_ = platform; }
    void setLogger  (Logger*    logger)   { logger_   = logger;   }

    void setOnUpdateStarted(std::function<void()>             cb) { onUpdateStarted_ = cb; }
    void setOnProgress     (std::function<void(int)>          cb) { onProgress_       = cb; }
    void setOnError        (std::function<void(const String&)> cb) { onError_         = cb; }

    // Runs a job on OtaTask instead of wherever system:update was dispatched
    // from (NetTask). If unset, jobs run synchronously on the calling thread.
    void setDispatcher(std::function<void(std::function<void()>)> d) { dispatch_ = d; }

    // wifi_watchdog (NetTask) checks this before attempting a WiFi reconnect,
    // so it doesn't call WiFi.begin() while OtaTask is mid-read on a socket.
    bool isUpdateInProgress() const { return updateInProgress_.load(std::memory_order_relaxed); }

    void registerWith(CommandHandler& handler);

private:
    IPlatform* platform_ = nullptr;
    Logger*    logger_   = nullptr;

    std::function<void()>             onUpdateStarted_;
    std::function<void(int)>          onProgress_;
    std::function<void(const String&)> onError_;
    std::function<void(std::function<void()>)> dispatch_;
    int lastProgressPct_ = -1;
    std::atomic<bool> updateInProgress_{false};

    void dispatch(std::function<void()> job);
    void handleUpdate(const String& url, RespondFn respond);
};
