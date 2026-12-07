#pragma once

#include <Arduino.h>

// ============================================================================
// LEAF EDGE — SYSTEM TYPES
// No sensor profiles. No actuator types. Pure runtime primitives.
// ============================================================================

enum class SystemStatus {
    BOOTING,
    INITIALIZING,
    RUNNING,
    ERROR,
    OTA_UPDATING
};

enum class NetworkStatus {
    DISCONNECTED,
    WIFI_CONNECTING,
    WIFI_CONNECTED,
    WIFI_FAILED,
    WIFI_RECONNECTING
};

enum class MQTTStatus {
    DISCONNECTED,
    CONNECTING,
    CONNECTED,
    FAILED,
    RECONNECTING,
    ERROR
};

enum class LEDStatus {
    OFF,
    BOOTING,
    WIFI_CONNECTING,
    WIFI_CONNECTED,
    RUNNING,
    NO_PROGRAM,
    ERROR,
    OTA_UPDATING
};

enum class TaskPriority {
    CRITICAL    = 4,
    HIGH_PRIO   = 3,
    NORMAL      = 2,
    LOW_PRIO    = 1,
    BACKGROUND  = 0
};

enum class LogLevel {
    TRACE   = 0,
    DEBUG   = 1,
    INFO    = 2,
    WARNING = 3,
    ERROR   = 4,
    FATAL   = 5
};

// Result of a primitive operation
struct OpResult {
    bool    ok;
    String  value;      // raw string result (bytes, float string, etc.)

    OpResult() : ok(false) {}
    OpResult(bool success, const String& v) : ok(success), value(v) {}
};
