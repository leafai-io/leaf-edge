#include "I2CDriver.h"
#include "../../diagnostics/SerialLock.h"
#include "../../../config.h"

I2CDriver::I2CDriver(TwoWire* wire) : wire_(wire) {}

bool I2CDriver::canHandle(const char* opName) const {
    return strcmp(opName, "I2C_WRITE") == 0
        || strcmp(opName, "I2C_READ")  == 0;
}

bool I2CDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    const char* opName = op["op"] | "";
    if (strcmp(opName, "I2C_WRITE") == 0) return handleWrite(op, ctx);
    if (strcmp(opName, "I2C_READ")  == 0) return handleRead (op, ctx);
    return false;
}

bool I2CDriver::handleWrite(JsonObjectConst op, ExecContext& ctx) {
    uint8_t addr = op["addr"] | 0u;
    if (addr == 0) {
        serialPrintln("[I2C] I2C_WRITE: missing 'addr'");
        return false;
    }

    wire_->beginTransmission(addr);

    if (op["data"].is<JsonArrayConst>()) {
        for (JsonVariantConst bv : op["data"].as<JsonArrayConst>())
            wire_->write(bv.as<uint8_t>());
    } else {
        String raw = resolveVar(op, ctx, "data");
        if (raw.isEmpty()) raw = op["data"] | "";
        for (char c : raw) wire_->write((uint8_t)c);
    }

    uint8_t err = wire_->endTransmission();
    if (err != 0) {
        serialPrintf("[I2C] I2C_WRITE error: %u (addr=0x%02X)\n", err, addr);
        return false;
    }
    return true;
}

bool I2CDriver::handleRead(JsonObjectConst op, ExecContext& ctx) {
    uint8_t     addr      = op["addr"]       | 0u;
    uint8_t     len       = op["len"]        | 1u;
    uint8_t     skip      = op["skip"]       | 0u;
    uint32_t    timeoutMs = op["timeout_ms"] | (uint32_t)ENGINE_I2C_TIMEOUT_MS;
    const char* format    = op["format"]     | "ascii";

    if (addr == 0) {
        serialPrintln("[I2C] I2C_READ: missing 'addr'");
        return false;
    }

    uint32_t start = millis();
    while (wire_->requestFrom((uint8_t)addr, len) == 0) {
        if (millis() - start > timeoutMs) {
            serialPrintf("[I2C] I2C_READ timeout (addr=0x%02X)\n", addr);
            return false;
        }
        delay(10);
    }

    for (uint8_t i = 0; i < skip && wire_->available(); i++) wire_->read();

    // "hex" preserves every byte (incl. 0x00) for binary sensor replies, e.g.
    // a measurement + CRC word — the default "ascii" mode below stops at the
    // first NUL and is only safe for text-protocol peripherals.
    if (strcmp(format, "hex") == 0) {
        String hex;
        char   hexBuf[4];
        bool   first = true;
        while (wire_->available()) {
            snprintf(hexBuf, sizeof(hexBuf), first ? "%02X" : " %02X", (uint8_t)wire_->read());
            hex += hexBuf;
            first = false;
        }
        ctx.set(String(op["store"] | "result"), hex);
        return true;
    }

    String result;
    while (wire_->available()) {
        char c = (char)wire_->read();
        if (c == '\0') break;
        result += c;
    }
    result.trim();

    ctx.set(String(op["store"] | "result"), result);
    return true;
}
