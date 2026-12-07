#include "ESP32Platform.h"
#include <Arduino.h>
#include <esp_sleep.h>

void ESP32Platform::restart() {
    ESP.restart();
}

size_t ESP32Platform::freeHeap() const {
    return ESP.getFreeHeap();
}

void ESP32Platform::deepSleep(uint64_t ms) {
    esp_deep_sleep(ms * 1000ULL);  // API takes microseconds
}
