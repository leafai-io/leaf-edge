#include "UARTDriver.h"
#include "../../diagnostics/SerialLock.h"
#include "../../../config.h"

UARTDriver::UARTDriver(HardwareSerial* serial)
    : uart_(serial)
    , currentBaud_(0)
    , currentRxPin_(-1)
    , currentTxPin_(-1)
    , currentDeRePin_(-1) {}

bool UARTDriver::canHandle(const char* opName) const {
    return strcmp(opName, "UART_WRITE") == 0
        || strcmp(opName, "UART_READ")  == 0
        || strcmp(opName, "UART_POLL")  == 0;
}

bool UARTDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    const char* opName = op["op"] | "";
    if (strcmp(opName, "UART_WRITE") == 0) return handleWrite(op, ctx);
    if (strcmp(opName, "UART_READ")  == 0) return handleRead (op, ctx);
    if (strcmp(opName, "UART_POLL")  == 0) return handlePoll (op, ctx);
    return false;
}

void UARTDriver::ensureConfig(int rx, int tx, uint32_t baud, int deRe) {
    bool changed = (rx != currentRxPin_ || tx != currentTxPin_ || baud != currentBaud_);
    if (changed) {
        uart_->end();
        uart_->begin(baud, SERIAL_8N1, rx, tx);
        currentBaud_  = baud;
        currentRxPin_ = rx;
        currentTxPin_ = tx;
        delay(10);
    }
    if (deRe >= 0 && deRe != currentDeRePin_) {
        pinMode(deRe, OUTPUT);
        digitalWrite(deRe, LOW);
        currentDeRePin_ = deRe;
    }
}

bool UARTDriver::handleWrite(JsonObjectConst op, ExecContext& ctx) {
    // rx/tx/baud/de_re fall back to the already-configured port when omitted —
    // routines only need to specify them on the UART_WRITE that opens the
    // port (e.g. a trigger command); subsequent WRITE ops in the same
    // routine (e.g. the "read results" command after a UART_POLL) reuse it,
    // exactly like docs/ops.md's SLT5007 example does.
    int      rx   = op["rx"]   | currentRxPin_;
    int      tx   = op["tx"]   | currentTxPin_;
    uint32_t baud = op["baud"] | (currentBaud_ != 0 ? currentBaud_ : (uint32_t)9600);

    if (rx < 0 || tx < 0) {
        serialPrintln("[UART] UART_WRITE: missing 'rx' or 'tx' pin in op");
        return false;
    }
    int      deRe = op["de_re"] | currentDeRePin_;

    ensureConfig(rx, tx, baud, deRe);

    if (deRe >= 0) { digitalWrite(deRe, HIGH); delayMicroseconds(50); }

    if (op["bytes"].is<JsonArrayConst>()) {
        for (JsonVariantConst bv : op["bytes"].as<JsonArrayConst>())
            uart_->write((uint8_t)bv.as<int>());
    } else {
        String data = resolveVar(op, ctx, "data");
        if (data.isEmpty()) data = op["data"] | "";
        data.replace("\\r", "\r");
        data.replace("\\n", "\n");
        uart_->print(data);
    }

    uart_->flush();
    if (deRe >= 0) { delayMicroseconds(50); digitalWrite(deRe, LOW); }
    return true;
}

bool UARTDriver::handleRead(JsonObjectConst op, ExecContext& ctx) {
    uint32_t    timeoutMs = op["timeout_ms"] | (uint32_t)ENGINE_UART_TIMEOUT_MS;
    uint16_t    maxLen    = op["len"]        | 64u;
    const char* term      = op["until"]      | "";
    const char* format    = op["format"]     | "";
    bool        hexMode   = strcmp(format, "hex") == 0;

    uart_->setTimeout(timeoutMs);

    if (strlen(term) > 0 && !hexMode) {
        String s = uart_->readStringUntil(term[0]);
        s.trim();
        ctx.set(String(op["store"] | "result"), s);
        return true;
    }

    uint8_t buf[256];
    size_t  n = uart_->readBytes(buf, min((size_t)maxLen, sizeof(buf)));

    String result;
    if (hexMode) {
        char hexBuf[8];
        for (size_t i = 0; i < n; i++) {
            snprintf(hexBuf, sizeof(hexBuf), i == 0 ? "%02X" : " %02X", buf[i]);
            result += hexBuf;
        }
    } else {
        buf[n] = '\0';
        result = String((char*)buf);
        result.trim();
    }

    ctx.set(String(op["store"] | "result"), result);
    return true;
}

bool UARTDriver::handlePoll(JsonObjectConst op, ExecContext& ctx) {
    if (!op["bytes"].is<JsonArrayConst>()) {
        serialPrintln("[UART] UART_POLL: missing 'bytes'");
        return false;
    }

    uint8_t cmdBuf[32];
    uint8_t cmdLen = 0;
    for (JsonVariantConst bv : op["bytes"].as<JsonArrayConst>()) {
        if (cmdLen >= sizeof(cmdBuf)) break;
        cmdBuf[cmdLen++] = (uint8_t)bv.as<int>();
    }

    int      deRe       = op["de_re"]         | -1;
    uint16_t readLen    = op["read_len"]       | 6u;
    uint8_t  checkOff   = op["check_offset"]   | 0u;
    uint8_t  checkVal   = op["check_value"]    | 1u;
    uint8_t  maxRetries = op["max_retries"]    | 10u;
    uint32_t retryDelay = op["retry_delay_ms"] | 100u;
    uint32_t timeoutMs  = op["timeout_ms"]     | (uint32_t)ENGINE_UART_TIMEOUT_MS;

    uart_->setTimeout(timeoutMs);

    for (int attempt = 0; attempt < maxRetries; attempt++) {
        if (deRe >= 0) { digitalWrite(deRe, HIGH); delayMicroseconds(50); }
        uart_->write(cmdBuf, cmdLen);
        uart_->flush();
        if (deRe >= 0) { delayMicroseconds(50); digitalWrite(deRe, LOW); }

        uint8_t buf[64];
        size_t  n = uart_->readBytes(buf, min((size_t)readLen, sizeof(buf)));

        if (n > (size_t)checkOff && buf[checkOff] == checkVal) {
            const char* storeName = op["store"] | "";
            if (strlen(storeName) > 0) {
                String hex;
                char hexBuf[8];
                for (size_t i = 0; i < n; i++) {
                    snprintf(hexBuf, sizeof(hexBuf), i == 0 ? "%02X" : " %02X", buf[i]);
                    hex += hexBuf;
                }
                ctx.set(String(storeName), hex);
            }
            serialPrintf("[UART] UART_POLL: ready after %d attempt(s)\n", attempt + 1);
            return true;
        }

        serialPrintf("[UART] UART_POLL: attempt %d/%d — byte[%u]=0x%02X (want 0x%02X)\n",
                      attempt + 1, maxRetries,
                      checkOff, (n > (size_t)checkOff ? buf[checkOff] : 0xFF), checkVal);

        if (attempt < maxRetries - 1) delay(retryDelay);
    }

    serialPrintf("[UART] UART_POLL: condition not met after %d attempts\n", maxRetries);
    return false;
}
