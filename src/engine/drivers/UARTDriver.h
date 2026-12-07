#pragma once
#include <Arduino.h>
#include "../IOpDriver.h"

// Handles: UART_WRITE, UART_READ, UART_POLL
// Owns the HardwareSerial reference and tracks current baud/pin config.
class UARTDriver : public IOpDriver {
public:
    explicit UARTDriver(HardwareSerial* serial = &Serial2);

    bool canHandle(const char* opName) const override;
    bool execute(JsonObjectConst op, ExecContext& ctx) override;

private:
    HardwareSerial* uart_;
    uint32_t currentBaud_;
    int      currentRxPin_;
    int      currentTxPin_;
    int      currentDeRePin_;

    void ensureConfig(int rx, int tx, uint32_t baud, int deRe);
    bool handleWrite(JsonObjectConst op, ExecContext& ctx);
    bool handleRead (JsonObjectConst op, ExecContext& ctx);
    bool handlePoll (JsonObjectConst op, ExecContext& ctx);
};
