#include "LeafEdge.h"
#include "../config.h"
#include <Wire.h>
#ifdef LED_TYPE_WS2812B
#include "engine/drivers/WS2812Driver.h"
#elif defined(LED_TYPE_RGB)
#include "engine/drivers/RGBDriver.h"
#endif
#include <time.h>
#include "network/MQTTTransport.h"
#include "platform/ESP32Platform.h"
#include "setup/SerialSetupTransport.h"
#include "setup/modules/SerialSetupModule.h"
#include "setup/modules/WiFiSetupModule.h"
#include "setup/modules/MQTTSetupModule.h"
#include "setup/modules/HardwareSetupModule.h"
#include "engine/drivers/UARTDriver.h"
#include "engine/drivers/I2CDriver.h"
#include "engine/drivers/SDI12Driver.h"
#include "engine/drivers/PWMDriver.h"
#include "engine/drivers/DACDriver.h"
#include "engine/drivers/ADCDriver.h"
#include "engine/drivers/GPIODriver.h"
#include "engine/drivers/PulseCounterDriver.h"
#include "engine/drivers/OneWireDriver.h"

LeafEdge::LeafEdge()
    : setupHandler_(&config_, &logger_)
    , serialCmd_(&config_, &logger_)
    , status_(SystemStatus::BOOTING) {}

LeafEdge::~LeafEdge() {
    delete platform_;
    delete transport_;
    delete setupTransport_;
}

// ── Initialize ────────────────────────────────────────────────────────────────

void LeafEdge::initialize() {
    Serial.begin(SERIAL_BAUD_RATE);
    delay(1000);

    // ── Logger ────────────────────────────────────────────────────────────────
    logger_.initialize(LogLevel::DEBUG, true);
    logger_.info("LeafEdge", "=== Leaf Edge Runtime v" FIRMWARE_VERSION " ===");

    status_ = SystemStatus::INITIALIZING;

    // ── Config ────────────────────────────────────────────────────────────────
    config_.load();
    logger_.info("LeafEdge", "Device: " + config_.getDeviceName() +
                              " | Serial: " + config_.getSerialNumber());

    // Status LED — type selected by build env, pin(s) from NVS, signal booting (dim blue)
#ifdef LED_TYPE_WS2812B
    { auto* d = new WS2812Driver(config_.getSystemPin(SYSP_WS2812_DATA));
      statusLed_ = d; statusLedDriver_ = d; }
#elif defined(LED_TYPE_RGB)
    { auto* d = new RGBDriver(config_.getSystemPin(SYSP_RGB_R),
                              config_.getSystemPin(SYSP_RGB_G),
                              config_.getSystemPin(SYSP_RGB_B));
      statusLed_ = d; statusLedDriver_ = d; }
#endif
    ledStatus_.begin(statusLed_);
    ledStatus_.setStatus(LEDStatus::BOOTING);  // dim blue — direct call OK, LedTask not started yet
    startLedTask();

    // ── Platform ──────────────────────────────────────────────────────────────
    platform_ = new ESP32Platform();
    setupHandler_.setPlatform(platform_);

    // ── Setup modules ─────────────────────────────────────────────────────────
    // Each module brings its own commands, validation, and info line.
    // For a CAN build: swap these for CANSetupModule, omit WiFi/MQTT modules.
    setupHandler_.registerModule(new SerialSetupModule(&config_, &logger_));
    setupHandler_.registerModule(new WiFiSetupModule(&config_, &logger_));
    setupHandler_.registerModule(new MQTTSetupModule(&config_, &logger_));
    setupHandler_.registerModule(new HardwareSetupModule(&config_, &logger_));

    if (config_.isFactoryMode()) {
        logger_.warning("LeafEdge", "Factory mode — entering serial configuration shell");
        setupTransport_ = new SerialSetupTransport(&setupHandler_);
        setupTransport_->run();  // blocking — exits only via platform_->restart()
    }

    serialCmd_.setOnWiFiChanged([this]() {
        // wifi_/transport_ are NetTask-exclusive as of Phase 2 — defer the
        // actual (re)connect to NetTask instead of touching them from here
        // (the main-loop thread, via serialCmd_.poll()).
        requestWifiReconnect();
    });
    serialCmd_.setOnReboot([this]() {
        if (platform_) platform_->restart();
    });

    logger_.setLogLevel(config_.getLogLevel());

    // ── I2C ───────────────────────────────────────────────────────────────────
    Wire.begin();

    // ── Task managers ─────────────────────────────────────────────────────────
    netTaskMgr_.initialize();
    engineTaskMgr_.initialize();

    // ── WiFi ──────────────────────────────────────────────────────────────────
    wifi_.initialize();
    connectWiFi();

    // ── Transport (MQTT) ──────────────────────────────────────────────────────
    auto* mqtt = new MQTTTransport();
    mqtt->configure(config_.getMQTTServer(), config_.getMQTTPort(),
                    config_.getMQTTUsername(), config_.getMQTTPassword(),
                    config_.getSerialNumber(), config_.getMQTTUseTls());
    transport_ = mqtt;

    transport_->setConnectedCallback   ([this]()                            { onTransportConnected(); });
    transport_->setDisconnectedCallback([this]()                            { onTransportDisconnected(); });
    transport_->setMessageCallback([this](const String& t, const String& p) { onTransportMessage(t, p); });

    if (!config_.isFactoryMode()) connectTransport();

    // ── Execution engine ──────────────────────────────────────────────────────
    engine_.setLogger(&logger_);
    engine_.registerDriver(new UARTDriver(&Serial2));
    engine_.registerDriver(new I2CDriver(&Wire));
    engine_.registerDriver(new SDI12Driver());
    engine_.registerDriver(new PWMDriver());
    engine_.registerDriver(new DACDriver(&Wire));
    engine_.registerDriver(new ADCDriver());
    engine_.registerDriver(new GPIODriver());
    engine_.registerDriver(new PulseCounterDriver());
    engine_.registerDriver(new OneWireDriver());
    if (statusLedDriver_) engine_.registerDriver(statusLedDriver_);

    engine_.setDataTopic(config_.topicData());
    engine_.setResponseTopic(config_.topicResponse());
    engine_.setPublishCallback([this](const String& topic, const String& payload) {
        return requestPublish(topic, payload);
    });

    // ── Command handler ───────────────────────────────────────────────────────
    cmdHandler_.setResponseTopic(config_.topicResponse());
    cmdHandler_.setResponseCallback([this](const String& topic, const String& payload) {
        return requestPublish(topic, payload);
    });

    sysModule_.setPlatform(platform_);
    sysModule_.setConfig(&config_);
    sysModule_.registerWith(cmdHandler_);

    runtimeModule_.setEngine(&engine_);
    runtimeModule_.setStore(&programStore_);
    runtimeModule_.setOnProgramLoaded ([this]() { clearScheduledTasks(); registerScheduledTasks(); });
    runtimeModule_.setOnProgramCleared([this]() { clearScheduledTasks(); });
    // runtime:* commands touch engine_/programStore_, which are EngineTask-
    // exclusive as of Phase 3 — hand them off instead of running them wherever
    // the MQTT message was dispatched from (NetTask).
    runtimeModule_.setDispatcher([this](std::function<void()> job) { dispatchToEngineTask(std::move(job)); });
    runtimeModule_.registerWith(cmdHandler_);

    otaModule_.setPlatform(platform_);
    otaModule_.setLogger(&logger_);
    // OTA runs on its own OtaTask, not NetTask (Phase 2b) — httpUpdate.update()
    // blocking NetTask itself was found to stall NetTask's own publish-queue
    // draining and heartbeat/watchdog during a real hardware test.
    otaModule_.setDispatcher([this](std::function<void()> job) { dispatchToOtaTask(std::move(job)); });
    otaModule_.setOnUpdateStarted([this]() {
        status_ = SystemStatus::OTA_UPDATING;
        setLedStatus(LEDStatus::OTA_UPDATING);
    });
    otaModule_.setOnProgress([this](int pct) {
        // LED keeps animating on its own task now — no manual pump needed here.
        // Publish progress to MQTT so leaf-studio can show a progress bar
        if (transport_ && transport_->isConnected()) {
            DynamicJsonDocument doc(64);
            doc["progress"] = pct;
            String payload;
            serializeJson(doc, payload);
            requestPublish(config_.topicOta(), payload);
        }
    });
    otaModule_.setOnError([this](const String& message) {
        status_ = SystemStatus::ERROR;
        setLedStatus(LEDStatus::ERROR);
        if (transport_ && transport_->isConnected()) {
            DynamicJsonDocument doc(192);
            doc["error"] = message;
            String payload;
            serializeJson(doc, payload);
            requestPublish(config_.topicOta(), payload);
        }
    });
    otaModule_.registerWith(cmdHandler_);

    // ── Load persisted program ────────────────────────────────────────────────
    loadAndScheduleProgram();
    startEngineTask();
    startOtaTask();

    // NetTask owns wifi_/transport_ from here on — heartbeat/wifi_watchdog/
    // link_status run on its own private scheduler (netTaskMgr_). routine:*/
    // clock_watcher run on engineTaskMgr_ (EngineTask). OTA runs on its own
    // OtaTask (Phase 2b). Nothing shares a TaskManager instance or a task
    // across threads anymore.

    // ── Heartbeat task ────────────────────────────────────────────────────────
    netTaskMgr_.addTask("heartbeat", [this]() { publishHeartbeat(); },
                     config_.getHeartbeatInterval(), TaskPriority::LOW_PRIO);

    // ── WiFi watchdog task ────────────────────────────────────────────────────
    netTaskMgr_.addTask("wifi_watchdog", [this]() {
        wifi_.update();
        // Don't race an in-progress OTA download's socket read with a fresh
        // WiFi.begin() — if the link is genuinely down, the download will
        // fail on its own and the watchdog resumes on the next tick.
        if (!wifi_.isConnected() && config_.hasWiFiCredentials() && !otaModule_.isUpdateInProgress()) {
            logger_.warning("LeafEdge", "WiFi lost — reconnecting");
            setLedStatus(LEDStatus::WIFI_CONNECTING);  // orange pulse = (re)connecting
            connectWiFi();
            if (!config_.isFactoryMode()) connectTransport();
        }
    }, 15000, TaskPriority::HIGH_PRIO);

    // ── Link status LED task ────────────────────────────────────────────────────
    // Continuously reflects live connectivity on the status LED, so connection
    // problems are surfaced during runtime — not just at boot.
    netTaskMgr_.addTask("link_status", [this]() { evaluateLinkStatus(); },
                     2000, TaskPriority::NORMAL);

    startNetTask();

    status_ = SystemStatus::RUNNING;
    logger_.info("LeafEdge", "Runtime ready. Tasks: " + String(engineTaskMgr_.getTaskCount()) +
                              " on EngineTask, " + String(netTaskMgr_.getTaskCount()) + " on NetTask");
}

// ── Update (main loop) ────────────────────────────────────────────────────────
//
// Runs on the default Arduino loop task. Networking (WiFi/MQTT/OTA) now runs on
// NetTask, LED rendering on LedTask, and routine execution on EngineTask (see
// startNetTask()/startLedTask()/startEngineTask()) — this loop only drives
// serial command polling.

void LeafEdge::update() {
    serialCmd_.poll();
}

// ── LedTask ────────────────────────────────────────────────────────────────────
// See docs/freertos-migration-plan.md, Phase 1: LedTask owns ledStatus_/the LED
// hardware exclusively and renders at a steady ~25ms cadence (matching
// StatusIndicator's internal frame throttle) regardless of what any other task
// is doing — including a blocking OTA download on the main loop.

void LeafEdge::startLedTask() {
    ledQueue_ = xQueueCreate(8, sizeof(LedCommand));
    xTaskCreatePinnedToCore(ledTaskThunk, "LedTask", 3072, this, 1, &ledTaskHandle_, 1);
}

void LeafEdge::ledTaskThunk(void* param) {
    static_cast<LeafEdge*>(param)->ledTaskLoop();
}

void LeafEdge::ledTaskLoop() {
    const TickType_t frameTicks = pdMS_TO_TICKS(25);
    LedCommand cmd;
    for (;;) {
        while (ledQueue_ && xQueueReceive(ledQueue_, &cmd, 0) == pdTRUE) {
            if (cmd.type == LedCommand::Type::SetStatus) ledStatus_.setStatus(cmd.status);
            else                                          ledStatus_.breatheOnce(cmd.r, cmd.g, cmd.b);
        }
        ledStatus_.update();
        vTaskDelay(frameTicks);
    }
}

void LeafEdge::setLedStatus(LEDStatus s) {
    if (!ledQueue_) { ledStatus_.setStatus(s); return; }
    LedCommand cmd{ LedCommand::Type::SetStatus, s, 0, 0, 0 };
    xQueueSend(ledQueue_, &cmd, 0);
}

void LeafEdge::ledBreatheOnce(uint8_t r, uint8_t g, uint8_t b) {
    if (!ledQueue_) { ledStatus_.breatheOnce(r, g, b); return; }
    LedCommand cmd{ LedCommand::Type::Breathe, LEDStatus::OFF, r, g, b };
    xQueueSend(ledQueue_, &cmd, 0);
}

// ── NetTask ────────────────────────────────────────────────────────────────────
// See docs/freertos-migration-plan.md, Phase 2: NetTask owns wifi_/transport_
// exclusively (PubSubClient is not thread-safe) so a WiFi reconnect or an MQTT
// reconnect never stalls serial command polling or routine execution again.
//
// Commands are still parsed and routed synchronously from inside
// transport_->update() (so system:* commands other than update run on NetTask
// itself), but runtime:* commands (touch engine_/programStore_) go to
// EngineTask and system:update goes to OtaTask (see dispatchToEngineTask()/
// dispatchToOtaTask() below) instead of running wherever the MQTT message
// happened to be dispatched from. OTA used to run inline on NetTask too
// (Phase 2), but a hardware test showed httpUpdate.update() blocking NetTask
// for the whole download also starved netPublishQueue_'s draining and
// netTaskMgr_'s heartbeat/watchdog — see Phase 2b.

void LeafEdge::startNetTask() {
    netPublishQueue_ = xQueueCreate(8, sizeof(NetPublishRequest));
    xTaskCreatePinnedToCore(netTaskThunk, "NetTask", 8192, this, 1, &netTaskHandle_, 0);
}

void LeafEdge::netTaskThunk(void* param) {
    static_cast<LeafEdge*>(param)->netTaskLoop();
}

void LeafEdge::netTaskLoop() {
    // 50ms instead of 20ms: gives OtaTask (same core, higher priority) more
    // headroom during a download without meaningfully hurting MQTT keepalive/
    // responsiveness (see docs/freertos-migration-plan.md, Phase 2b).
    const TickType_t loopTicks = pdMS_TO_TICKS(50);
    NetPublishRequest req;
    for (;;) {
        while (netPublishQueue_ && xQueueReceive(netPublishQueue_, &req, 0) == pdTRUE) {
            if (transport_) transport_->publish(*req.topic, *req.payload);
            delete req.topic;
            delete req.payload;
        }

        if (wifiReconnectRequested_.exchange(false)) {
            connectWiFi();
            if (!config_.isFactoryMode()) connectTransport();
        }

        if (transport_) transport_->update();
        netTaskMgr_.update();

        vTaskDelay(loopTicks);
    }
}

bool LeafEdge::requestPublish(const String& topic, const String& payload) {
    if (!netPublishQueue_) {
        // Before NetTask starts (boot-time only) — no cross-task risk yet.
        return transport_ ? transport_->publish(topic, payload) : false;
    }
    NetPublishRequest req{ new String(topic), new String(payload) };
    if (xQueueSend(netPublishQueue_, &req, 0) != pdTRUE) {
        delete req.topic;
        delete req.payload;
        return false;  // queue full — dropped, same best-effort semantics as QoS0 MQTT
    }
    return true;  // enqueued, not yet necessarily transmitted
}

// ── OtaTask ────────────────────────────────────────────────────────────────────
// See docs/freertos-migration-plan.md, Phase 2b: OtaTask owns otaModule_
// exclusively, separate from NetTask, so a long httpUpdate.update() download
// can no longer starve NetTask's own publish-queue draining or its
// heartbeat/wifi_watchdog/link_status tasks. Purely event-driven — no
// periodic scheduler of its own — so it blocks on an empty queue instead of
// polling like the other tasks (system:update is rare; no need to wake every
// 20ms just to find nothing to do).
//
// Priority 2 (one above NetTask/EngineTask/LedTask's default 1): a hardware
// test showed plain scheduling jitter from NetTask polling MQTT on the same
// core was enough to trip HTTPClient's read timeout during a download: with
// both at equal priority, FreeRTOS round-robins them, and NetTask waking every
// tick was enough to delay OtaTask's socket reads. Giving OtaTask priority
// means the scheduler favors it whenever both are ready, at the cost of
// (harmlessly) delaying NetTask's own tick by a similarly small margin.
void LeafEdge::startOtaTask() {
    otaJobQueue_ = xQueueCreate(4, sizeof(std::function<void()>*));
    xTaskCreatePinnedToCore(otaTaskThunk, "OtaTask", 8192, this, 2, &otaTaskHandle_, 0);
}

void LeafEdge::otaTaskThunk(void* param) {
    static_cast<LeafEdge*>(param)->otaTaskLoop();
}

void LeafEdge::otaTaskLoop() {
    std::function<void()>* job;
    for (;;) {
        if (xQueueReceive(otaJobQueue_, &job, portMAX_DELAY) == pdTRUE) {
            (*job)();
            delete job;
        }
    }
}

void LeafEdge::dispatchToOtaTask(std::function<void()> job) {
    if (!otaJobQueue_) {
        job();  // boot-time only (before OtaTask starts) — no cross-task risk yet
        return;
    }
    auto* fn = new std::function<void()>(std::move(job));
    if (xQueueSend(otaJobQueue_, &fn, 0) != pdTRUE) {
        delete fn;  // queue full (extremely unlikely — one OTA at a time) — dropped
    }
}

// ── EngineTask ─────────────────────────────────────────────────────────────────
// See docs/freertos-migration-plan.md, Phase 3: EngineTask owns engine_/
// programStore_/all IOpDriver hardware (incl. the shared I2C bus) exclusively.
// Scheduled routine:*/clock_watcher tasks run on its own private scheduler
// (engineTaskMgr_), and runtime:configure/exec/status/clear arrive as jobs on
// engineJobQueue_ (posted by RuntimeModule's dispatcher, set up in
// initialize()) instead of being called directly from wherever the MQTT
// message was dispatched (NetTask). A job is a heap-allocated std::function<
// void()> — same "transfer ownership through a POD pointer" pattern as
// NetPublishRequest, generalized: the queue only ever moves a pointer, so the
// closure's captured String/RespondFn are copy-constructed correctly on the
// heap and never touched by FreeRTOS's own memcpy.
//
// Priority 2, one above LedTask's default 1 (Phase 6): both share Core 1, and
// RS485 drivers (UARTDriver::handleWrite/handlePoll) toggle the de_re pin
// around the actual UART write with microsecond-scale delayMicroseconds(50)
// gaps — a same-priority round-robin preemption by LedTask landing in that
// window can hold the transceiver in transmit-enable a tick too long and
// clip the start of the sensor's reply, producing a stable but wrong
// check_offset byte on every retry (field report: SLT5007 UART_POLL never
// reaching check_value, see git history around this commit). This is the
// same class of bug already fixed once for NetTask/OtaTask (Phase 2c) by
// giving OtaTask priority — EngineTask needed the analogous bump over
// LedTask. EngineTask still blocks (yields) during delay()/UART read waits,
// so LedTask keeps rendering smoothly between routine ops; it just can't
// interrupt the sub-millisecond turnaround sections anymore.
void LeafEdge::startEngineTask() {
    engineJobQueue_ = xQueueCreate(8, sizeof(std::function<void()>*));
    xTaskCreatePinnedToCore(engineTaskThunk, "EngineTask", 6144, this, 2, &engineTaskHandle_, 1);
}

void LeafEdge::engineTaskThunk(void* param) {
    static_cast<LeafEdge*>(param)->engineTaskLoop();
}

void LeafEdge::engineTaskLoop() {
    const TickType_t loopTicks = pdMS_TO_TICKS(20);
    std::function<void()>* job;
    for (;;) {
        while (engineJobQueue_ && xQueueReceive(engineJobQueue_, &job, 0) == pdTRUE) {
            (*job)();
            delete job;
        }
        engineTaskMgr_.update();
        vTaskDelay(loopTicks);
    }
}

void LeafEdge::dispatchToEngineTask(std::function<void()> job) {
    if (!engineJobQueue_) {
        job();  // boot-time only (before EngineTask starts) — no cross-task risk yet
        return;
    }
    auto* fn = new std::function<void()>(std::move(job));
    if (xQueueSend(engineJobQueue_, &fn, 0) != pdTRUE) {
        delete fn;  // queue full — dropped; the caller's respond() simply never fires
    }
}

// ── WiFi / Transport connection ───────────────────────────────────────────────

void LeafEdge::connectWiFi() {
    if (!config_.hasWiFiCredentials()) {
        logger_.warning("LeafEdge", "No WiFi credentials");
        setLedStatus(LEDStatus::ERROR);  // red = misconfigured
        return;
    }
    logger_.info("LeafEdge", "Connecting WiFi: " + config_.getWiFiSSID());
    setLedStatus(LEDStatus::WIFI_CONNECTING);  // orange pulse
    if (wifi_.connect(config_.getWiFiSSID(), config_.getWiFiPassword())) {
        // Gateway/Subnet mit ausgeben — hilft zu erkennen, ob das Gerät im
        // erwarteten Subnetz/Netzsegment des Brokers gelandet ist (z.B. Gast-
        // WLAN ohne Route zum Broker sähe hier sofort falsch aus).
        logger_.info("LeafEdge", "WiFi connected: " + wifi_.getIPAddress() +
                                  " | Gateway: " + wifi_.getGatewayIP() +
                                  " | Subnet: " + wifi_.getSubnetMask());
        syncNTP();
    } else {
        logger_.error("LeafEdge", "WiFi connection failed");
        setLedStatus(LEDStatus::ERROR);  // red
    }
}

void LeafEdge::syncNTP() {
    configTime(0, 0, "pool.ntp.org", "time.google.com");
    logger_.info("LeafEdge", "NTP sync started (UTC base, per-entry timezone)");
}

void LeafEdge::connectTransport() {
    if (!transport_) return;
    logger_.info("LeafEdge", "Connecting transport");
    setLedStatus(LEDStatus::WIFI_CONNECTING);  // orange pulse while linking
    if (transport_->connect()) {
        logger_.info("LeafEdge", "Transport connected");  // green breath fired in onTransportConnected()
    } else {
        logger_.error("LeafEdge", "Transport connection failed — will retry in background");
        // leave orange pulse — background reconnect is in progress
    }
}

// ── Program loading ───────────────────────────────────────────────────────────

void LeafEdge::loadAndScheduleProgram() {
    if (!programStore_.load()) {
        logger_.info("LeafEdge", "No program stored — waiting for runtime:configure");
        return;
    }
    if (engine_.loadProgram(programStore_.getDoc())) {
        registerScheduledTasks();
    } else {
        logger_.error("LeafEdge", "Stored program failed to load");
    }
}

void LeafEdge::registerScheduledTasks() {
    clearScheduledTasks();
    lastFiredMinute_.clear();

    bool hasTimeTasks = false;
    for (const ScheduleEntry& entry : engine_.getSchedule()) {
        if (entry.intervalMs > 0) {
            String taskName = "routine:" + entry.routine;
            String routine  = entry.routine;
            engineTaskMgr_.addTask(taskName, [this, routine]() {
                logger_.debug("LeafEdge", "Executing routine: " + routine);
                if (!engine_.executeRoutine(routine)) {
                    logger_.error("LeafEdge", "Routine failed: " + routine);
                }
            }, entry.intervalMs, TaskPriority::NORMAL, false, entry.offsetMs);
            logger_.info("LeafEdge", "Scheduled: " + taskName +
                                      " every " + String(entry.intervalMs) + "ms");
        } else {
            hasTimeTasks = true;
            logger_.info("LeafEdge", "Timed: routine:" + entry.routine +
                                      " at " + entry.triggerTime);
        }
    }

    if (hasTimeTasks) {
        engineTaskMgr_.addTask("clock_watcher", [this]() { checkTimeTasks(); },
                         30000, TaskPriority::NORMAL);
        logger_.info("LeafEdge", "Clock watcher active (30s)");
    }
}

void LeafEdge::clearScheduledTasks() {
    engineTaskMgr_.removeTasksByPrefix("routine:");
    engineTaskMgr_.removeTasksByPrefix("clock_watcher");
}

void LeafEdge::checkTimeTasks() {
    time_t now = time(nullptr);
    if (now < 1000000000UL) return;  // NTP not yet synced

    for (const ScheduleEntry& entry : engine_.getSchedule()) {
        if (entry.triggerTime.isEmpty()) continue;

        // Apply per-entry timezone offset, then interpret as UTC breakdown
        time_t localEpoch = now + (time_t)entry.timezone;
        struct tm t;
        gmtime_r(&localEpoch, &t);
        uint16_t curHHMM = (uint16_t)(t.tm_hour * 100 + t.tm_min);

        int hh = entry.triggerTime.substring(0, 2).toInt();
        int mm = entry.triggerTime.substring(3, 5).toInt();
        uint16_t targetHHMM = (uint16_t)(hh * 100 + mm);

        if (curHHMM != targetHHMM) continue;

        auto it = lastFiredMinute_.find(entry.routine);
        if (it != lastFiredMinute_.end() && it->second == curHHMM) continue;

        lastFiredMinute_[entry.routine] = curHHMM;
        logger_.info("LeafEdge", "Time trigger: " + entry.routine +
                                  " (" + entry.triggerTime + ")");
        if (!engine_.executeRoutine(entry.routine)) {
            logger_.error("LeafEdge", "Time routine failed: " + entry.routine);
        }
    }
}

// ── Heartbeat ─────────────────────────────────────────────────────────────────

void LeafEdge::publishHeartbeat() {
    if (!transport_ || !transport_->isConnected()) return;

    DynamicJsonDocument doc(384);
    doc["uptime_ms"]        = millis();
    doc["free_heap"]        = platform_ ? platform_->freeHeap() : 0;
    doc["has_program"]      = engine_.hasProgram();
    doc["wifi_rssi"]        = wifi_.getRSSI();
    doc["firmware_version"] = FIRMWARE_VERSION;

    String payload;
    serializeJson(doc, payload);
    requestPublish(config_.topicHeartbeat(), payload);
}

// ── Link status ───────────────────────────────────────────────────────────────

// Reconciles the status LED with the *current* connectivity every tick, so a
// link that drops during runtime is reflected — not only at boot. Drives the
// "problem" states here; the green connect-breath and the return to idle (off)
// are handled by the transport connect callback (onTransportConnected).
//
// Skipped while an OTA update is in progress: NetTask (and therefore this
// task) now stays alive and connected throughout a download (Phase 2b) —
// which means, without this guard, this fires every 2s and immediately
// overwrites the OTA_UPDATING LED status back to RUNNING, since WiFi/MQTT
// are still up. Before Phase 2b, OTA blocked NetTask entirely, so this task
// never got a chance to run mid-update and the bug was invisible.
void LeafEdge::evaluateLinkStatus() {
    if (otaModule_.isUpdateInProgress()) return;

    if (!config_.hasWiFiCredentials()) {
        setLedStatus(LEDStatus::ERROR);            // red = misconfigured
        return;
    }

    bool linkUp = wifi_.isConnected() && transport_ && transport_->isConnected();
    if (!linkUp) {
        setLedStatus(LEDStatus::WIFI_CONNECTING);  // orange pulse = link down
    } else {
        // Healthy: return to idle (off). No-op if already RUNNING, so a running
        // program keeps control of the LED.
        setLedStatus(LEDStatus::RUNNING);
    }
}

// ── Transport callbacks ───────────────────────────────────────────────────────

void LeafEdge::onTransportConnected() {
    transport_->setupDeviceChannel(config_.getSerialNumber());
    logger_.info("LeafEdge", "Transport ready: " + config_.topicCommand());

    // Acknowledge connect with a single green "breath", then rest (LED off).
    // Steady state = off, so a running program can drive the LED freely.
    setLedStatus(LEDStatus::RUNNING);
    ledBreatheOnce(0, 64, 0);  // green

    publishHeartbeat();
}

void LeafEdge::onTransportDisconnected() {
    logger_.warning("LeafEdge", "Transport disconnected — reconnecting");
    setLedStatus(LEDStatus::WIFI_CONNECTING);  // orange pulse = link down
}

void LeafEdge::onTransportMessage(const String& topic, const String& payload) {
    logger_.debug("LeafEdge", "Transport <- " + topic);
    cmdHandler_.processMessage(topic, payload);
}
