#pragma once

// ============================================================================
// LEAF EDGE — BOARD HARDWARE CONFIGURATION
// Board: Leaf Edge ESP32-S3 v1
//
// LED_TYPE is injected by the build environment (platformio.ini):
//   env:leaf-edge-node-2  -DLED_TYPE_RGB        classic 3-pin RGB via PWM
//   env:leaf-edge-node-3  -DLED_TYPE_WS2812B   addressable single-wire LED
// ============================================================================

// ── Serial (USB / Debug) ─────────────────────────────────────────────────────
#define SERIAL_BAUD_RATE        115200

// ── Status LED ───────────────────────────────────────────────────────────────
#if defined(LED_TYPE_WS2812B)
#define SYSP_WS2812_DATA        "ws2812_data"   // NVS key → DeviceModel.systemPins
#define LED_COUNT               1
#elif defined(LED_TYPE_RGB)
#define SYSP_RGB_R              "rgb_r"          // NVS key → DeviceModel.systemPins
#define SYSP_RGB_G              "rgb_g"
#define SYSP_RGB_B              "rgb_b"
#endif
