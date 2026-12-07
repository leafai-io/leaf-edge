#include "RGBDriver.h"

#ifdef LED_TYPE_RGB

RGBDriver::RGBDriver(int pinR, int pinG, int pinB)
    : pinR_(pinR), pinG_(pinG), pinB_(pinB), initialized_(false) {
    hwMutex_ = xSemaphoreCreateMutex();
}

RGBDriver::~RGBDriver() {
    vSemaphoreDelete(hwMutex_);
}

bool RGBDriver::canHandle(const char* opName) const {
    return strcmp(opName, "RGB_WRITE") == 0
        || strcmp(opName, "RGB_CLEAR") == 0;
}

bool RGBDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    const char* opName = op["op"] | "";
    if (strcmp(opName, "RGB_CLEAR") == 0) { clear(); return true; }

    uint8_t r = op["r"] | 0;
    uint8_t g = op["g"] | 0;
    uint8_t b = op["b"] | 0;
    setColor(r, g, b);
    return true;
}

void RGBDriver::setColor(uint8_t r, uint8_t g, uint8_t b) {
    ensureInit();
    if (!initialized_) return;
    xSemaphoreTake(hwMutex_, portMAX_DELAY);
    analogWrite(pinR_, r);
    analogWrite(pinG_, g);
    analogWrite(pinB_, b);
    xSemaphoreGive(hwMutex_);
}

void RGBDriver::clear() {
    ensureInit();
    if (!initialized_) return;
    xSemaphoreTake(hwMutex_, portMAX_DELAY);
    analogWrite(pinR_, 0);
    analogWrite(pinG_, 0);
    analogWrite(pinB_, 0);
    xSemaphoreGive(hwMutex_);
}

void RGBDriver::ensureInit() {
    if (initialized_) return;
    if (pinR_ < 0 || pinG_ < 0 || pinB_ < 0) return;
    xSemaphoreTake(hwMutex_, portMAX_DELAY);
    if (!initialized_) {
        pinMode(pinR_, OUTPUT);
        pinMode(pinG_, OUTPUT);
        pinMode(pinB_, OUTPUT);
        initialized_ = true;
    }
    xSemaphoreGive(hwMutex_);
}

#endif // LED_TYPE_RGB
