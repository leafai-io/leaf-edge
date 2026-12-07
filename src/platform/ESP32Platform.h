#pragma once

#include "IPlatform.h"

class ESP32Platform : public IPlatform {
public:
    void   restart()              override;
    size_t freeHeap()       const override;
    void   deepSleep(uint64_t ms) override;
};
