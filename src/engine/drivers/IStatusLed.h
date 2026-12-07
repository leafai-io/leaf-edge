#pragma once
#include <Arduino.h>

class IStatusLed {
public:
    virtual ~IStatusLed() = default;
    virtual void setColor(uint8_t r, uint8_t g, uint8_t b) = 0;
    virtual void clear() = 0;
};
