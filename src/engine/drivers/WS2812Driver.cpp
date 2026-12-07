#include "WS2812Driver.h"
#include "../../diagnostics/SerialLock.h"

#ifdef LED_TYPE_WS2812B

WS2812Driver::WS2812Driver(int pin)
    : pin_(pin), strip_(nullptr) {
    hwMutex_ = xSemaphoreCreateMutex();
}

WS2812Driver::~WS2812Driver() {
    delete strip_;
    vSemaphoreDelete(hwMutex_);
}

bool WS2812Driver::canHandle(const char* opName) const {
    return strcmp(opName, "WS2812_WRITE") == 0
        || strcmp(opName, "WS2812_CLEAR") == 0;
}

bool WS2812Driver::execute(JsonObjectConst op, ExecContext& ctx) {
    ensureInit();
    if (!strip_) return false;

    int pin = op["pin"] | -1;
    if (pin >= 0 && pin != pin_) {
        serialPrintf("[WS2812] pin mismatch: got %d, expected %d\n", pin, pin_);
        return false;
    }

    const char* opName = op["op"] | "";
    if (strcmp(opName, "WS2812_CLEAR") == 0) { clear(); return true; }

    uint8_t r = op["r"] | 0;
    uint8_t g = op["g"] | 0;
    uint8_t b = op["b"] | 0;
    setColor(r, g, b);
    return true;
}

void WS2812Driver::setColor(uint8_t r, uint8_t g, uint8_t b) {
    ensureInit();
    if (!strip_) return;
    xSemaphoreTake(hwMutex_, portMAX_DELAY);
    strip_->fill(strip_->Color(r, g, b));
    strip_->show();
    xSemaphoreGive(hwMutex_);
}

void WS2812Driver::clear() {
    ensureInit();
    if (!strip_) return;
    xSemaphoreTake(hwMutex_, portMAX_DELAY);
    strip_->clear();
    strip_->show();
    xSemaphoreGive(hwMutex_);
}

void WS2812Driver::ensureInit() {
    if (strip_) return;
    if (pin_ < 0) return;
    xSemaphoreTake(hwMutex_, portMAX_DELAY);
    if (!strip_) {
        strip_ = new Adafruit_NeoPixel(LED_COUNT, (uint16_t)pin_, NEO_GRB + NEO_KHZ800);
        strip_->begin();
        strip_->setBrightness(64);
    }
    xSemaphoreGive(hwMutex_);
}

#endif // LED_TYPE_WS2812B
