#pragma once

#include "board.h"

// ============================================================================
// LEAF EDGE — FIRMWARE BEHAVIOR CONFIGURATION
// Compile-time constants for firmware behavior.
// Pin assignments and board hardware live in board.h.
// Runtime configuration (WiFi, MQTT credentials) lives in NVS via RuntimeConfig.
// ============================================================================

#define FIRMWARE_VERSION        "0.2.10"
// Reported device type (MQTT "device"/"type" field, RuntimeConfig).
// Independent of the hardware revision (see platformio.ini env:leaf-edge-node-*).
#define DEVICE_TYPE             "leaf-edge"

// ============================================================================
// SERIAL SETUP MODE
// 0 = Human mode  — banner, local echo, prompt, readable responses
// 1 = Tool mode   — no echo, no banner, JSON input/output (production flashing)
// Override per PlatformIO environment:
//   build_flags = -DSERIAL_SETUP_JSON=1
// ============================================================================
#ifndef SERIAL_SETUP_JSON
#define SERIAL_SETUP_JSON       0
#endif

// ============================================================================
// MQTT TOPICS
// All topics: lai/devices/{serial}/...
// Override prefix per PlatformIO environment for dev/staging/production.
// ============================================================================
#define MQTT_TOPIC_PREFIX       "lai/devices/"
#define MQTT_TOPIC_COMMAND      "/command"
#define MQTT_TOPIC_RESPONSE     "/command_response"
#define MQTT_TOPIC_HEARTBEAT    "/heartbeat"
#define MQTT_TOPIC_DATA         "/data"
#define MQTT_TOPIC_OTA          "/ota"

// ============================================================================
// MQTT CONNECTION
// ============================================================================
#define MQTT_DEFAULT_PORT       1883
// Security-Hardening (Analyse-Session 2026-09-28) — Standard-MQTTS-Port,
// nur als Vorschlag/Default für die Provisionierung (siehe MQTTSetupModule
// "setmqtts"), der tatsächliche Port kommt wie bisher aus RuntimeConfig.
#define MQTT_DEFAULT_TLS_PORT   8883
#define MQTT_BUFFER_SIZE        8192        // Large buffer for program payloads
#define MQTT_RECONNECT_DELAY    5000

// ============================================================================
// TIMING
// ============================================================================
#define HEARTBEAT_INTERVAL      60000       // ms
#define WATCHDOG_TIMEOUT        60000       // ms

// ============================================================================
// WIFI
// ============================================================================
#define WIFI_MAX_RETRY          3
#define WIFI_RETRY_DELAY        5000
#define NETWORK_TIMEOUT         10000

// ============================================================================
// NVS PERSISTENT STORAGE
// ============================================================================
#define NVS_NAMESPACE           "leafedge"
#define NVS_KEY_CONFIG          "config"
#define NVS_KEY_PROGRAM         "program"
#define NVS_MAX_CONFIG_SIZE     4096
#define NVS_MAX_PROGRAM_SIZE    8192

// ============================================================================
// EXECUTION ENGINE
// ============================================================================
#define ENGINE_MAX_ROUTINES     16
#define ENGINE_MAX_OPS          64          // Max ops per routine
#define ENGINE_UART_TIMEOUT_MS  1000        // Default UART read timeout
#define ENGINE_I2C_TIMEOUT_MS   500         // Default I2C read timeout
#define ENGINE_ONEWIRE_CONVERT_MS 750       // Default DS18B20 12-bit conversion wait / poll ceiling
