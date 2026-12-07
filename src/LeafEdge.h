#pragma once

#include <map>
#include <atomic>
#include <functional>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include "EdgeTypes.h"
#include "diagnostics/Logger.h"
#include "diagnostics/StatusIndicator.h"
#include "core/TaskManager.h"
#include "core/CommandHandler.h"
#include "core/SerialCommandHandler.h"
#include "commands/SystemModule.h"
#include "commands/RuntimeModule.h"
#include "commands/OTAModule.h"
#include "network/WiFiManager.h"
#include "network/ITransport.h"
#include "platform/IPlatform.h"
#include "runtime/RuntimeConfig.h"
#include "runtime/ProgramStore.h"
#include "engine/ExecutionEngine.h"
#include "engine/drivers/IStatusLed.h"
#include "setup/SetupHandler.h"
#include "setup/ISetupTransport.h"

// ── LedTask messages ──────────────────────────────────────────────────────────
// LedTask (see docs/freertos-migration-plan.md, Phase 1) owns ledStatus_/the LED
// hardware exclusively; every other call site posts a command instead of calling
// ledStatus_ directly, so the ~25ms render cadence never depends on what any
// other task (e.g. a blocking OTA download) happens to be doing.
struct LedCommand {
    enum class Type { SetStatus, Breathe } type;
    LEDStatus status;
    uint8_t   r, g, b;
};

// ── NetTask messages ──────────────────────────────────────────────────────────
// NetTask (Phase 2 of the FreeRTOS migration — docs/freertos-migration-plan.md)
// owns wifi_/transport_ exclusively (OTAModule moved to its own OtaTask in
// Phase 2b — see below). Every other caller (engine SEND ops, command
// responses, OTA progress/error) hands a publish request through
// netPublishQueue_ instead of calling transport_ directly. The queue item holds
// heap pointers rather than String-by-value: FreeRTOS queues memcpy the item,
// which would silently duplicate a String's internal buffer pointer without
// running its copy constructor. NetTask takes ownership and deletes both
// strings after publishing.
struct NetPublishRequest {
    String* topic;
    String* payload;
};

class LeafEdge {
public:
    LeafEdge();
    ~LeafEdge();

    void initialize();
    void update();

private:
    // Core modules
    Logger          logger_;
    RuntimeConfig   config_;
    ProgramStore    programStore_;
    WiFiManager     wifi_;
    IPlatform*      platform_         = nullptr;
    ITransport*     transport_        = nullptr;
    IStatusLed*     statusLed_        = nullptr;
    IOpDriver*      statusLedDriver_  = nullptr;
    StatusIndicator ledStatus_;
    ExecutionEngine engine_;
    CommandHandler       cmdHandler_;
    SerialCommandHandler serialCmd_;
    SystemModule    sysModule_;
    RuntimeModule   runtimeModule_;
    OTAModule       otaModule_;
    SetupHandler    setupHandler_;
    ISetupTransport* setupTransport_ = nullptr;

    SystemStatus status_;

    // Tracks which time-triggered routines have fired for the current HH:MM,
    // preventing duplicate execution within the same minute.
    std::map<String, uint16_t> lastFiredMinute_;

    // LedTask (Phase 1 of the FreeRTOS migration) — see docs/freertos-migration-plan.md
    QueueHandle_t ledQueue_      = nullptr;
    TaskHandle_t  ledTaskHandle_ = nullptr;
    void startLedTask();
    static void ledTaskThunk(void* param);
    void ledTaskLoop();
    void setLedStatus(LEDStatus s);
    void ledBreatheOnce(uint8_t r, uint8_t g, uint8_t b);

    // NetTask (Phase 2 of the FreeRTOS migration) — see docs/freertos-migration-plan.md.
    // Private scheduler for NetTask's own periodic sub-tasks (heartbeat,
    // wifi_watchdog, link_status) — separate from engineTaskMgr_ (routine:*/
    // clock_watcher, on EngineTask).
    TaskManager   netTaskMgr_;
    QueueHandle_t netPublishQueue_ = nullptr;
    TaskHandle_t  netTaskHandle_   = nullptr;
    // Set by the serial "setwifi" callback (main-loop thread) instead of
    // calling connectWiFi()/connectTransport() directly — those now belong
    // exclusively to NetTask.
    std::atomic<bool> wifiReconnectRequested_{false};
    void startNetTask();
    static void netTaskThunk(void* param);
    void netTaskLoop();
    bool requestPublish(const String& topic, const String& payload);
    void requestWifiReconnect() { wifiReconnectRequested_.store(true, std::memory_order_relaxed); }

    // OtaTask (Phase 2b of the FreeRTOS migration, added after a hardware test
    // showed httpUpdate.update() blocking NetTask itself — see docs/freertos-
    // migration-plan.md) owns otaModule_ exclusively. Purely event-driven (no
    // periodic scheduler of its own), so it blocks on an empty queue instead
    // of polling like the other tasks.
    QueueHandle_t otaJobQueue_   = nullptr;
    TaskHandle_t  otaTaskHandle_ = nullptr;
    void startOtaTask();
    static void otaTaskThunk(void* param);
    void otaTaskLoop();
    void dispatchToOtaTask(std::function<void()> job);

    // EngineTask (Phase 3 of the FreeRTOS migration) — see docs/freertos-
    // migration-plan.md. Owns engine_/programStore_/all IOpDriver hardware
    // (incl. the shared I2C bus) exclusively: scheduled routine:*/clock_watcher
    // tasks run on its own private scheduler (engineTaskMgr_), and MQTT-driven
    // runtime:* commands (dispatched from RuntimeModule on NetTask) are handed
    // over as jobs instead of touching engine_/programStore_ from NetTask.
    TaskManager   engineTaskMgr_;
    QueueHandle_t engineJobQueue_   = nullptr;
    TaskHandle_t  engineTaskHandle_ = nullptr;
    void startEngineTask();
    static void engineTaskThunk(void* param);
    void engineTaskLoop();
    void dispatchToEngineTask(std::function<void()> job);

    void connectWiFi();
    void connectTransport();
    void syncNTP();
    void loadAndScheduleProgram();
    void registerScheduledTasks();
    void clearScheduledTasks();
    void checkTimeTasks();
    void publishHeartbeat();
    void evaluateLinkStatus();
    void onTransportConnected();
    void onTransportDisconnected();
    void onTransportMessage(const String& topic, const String& payload);
};
