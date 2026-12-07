#include "OneWireDriver.h"
#include "../../diagnostics/SerialLock.h"
#include "../../../config.h"

// DS18B20 / DS18S20 / DS1822 function commands
static constexpr uint8_t OW_CONVERT_T       = 0x44;
static constexpr uint8_t OW_READ_SCRATCHPAD = 0xBE;
static constexpr uint8_t OW_SCRATCHPAD_LEN  = 9;

// Safety ceiling for ONEWIRE_SEARCH so a shorted/noisy bus cannot spin forever.
static constexpr uint8_t OW_SEARCH_MAX_DEFAULT = 32;

OneWireDriver::OneWireDriver() : bus_(nullptr), currentPin_(-1) {}

OneWireDriver::~OneWireDriver() {
    delete bus_;
}

bool OneWireDriver::canHandle(const char* opName) const {
    return strcmp(opName, "ONEWIRE_READ")   == 0
        || strcmp(opName, "ONEWIRE_SEARCH") == 0;
}

bool OneWireDriver::execute(JsonObjectConst op, ExecContext& ctx) {
    const char* opName = op["op"] | "";
    if (strcmp(opName, "ONEWIRE_READ")   == 0) return handleRead  (op, ctx);
    if (strcmp(opName, "ONEWIRE_SEARCH") == 0) return handleSearch(op, ctx);
    return false;
}

void OneWireDriver::ensureBus(int pin) {
    if (bus_ && currentPin_ == pin) return;
    delete bus_;
    bus_ = new OneWire((uint8_t)pin);
    currentPin_ = pin;
}

int OneWireDriver::parseRom(const char* s, uint8_t out[8]) {
    if (!s || !strlen(s) || strcmp(s, "skip") == 0) return 0;

    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };

    int count = 0;
    for (const char* p = s; *p && count < 8; ) {
        while (*p == ' ' || *p == ':') p++;
        if (!*p) break;
        int h = hexVal(*p++);
        if (!*p) return -1;
        int l = hexVal(*p++);
        if (h < 0 || l < 0) return -1;
        out[count++] = (uint8_t)((h << 4) | l);
    }
    return count == 8 ? 8 : -1;
}

void OneWireDriver::appendRomHex(String& out, const uint8_t rom[8]) {
    char hexBuf[3];
    for (uint8_t i = 0; i < 8; i++) {
        snprintf(hexBuf, sizeof(hexBuf), "%02X", rom[i]);
        out += hexBuf;
    }
}

// ── ONEWIRE_READ ─────────────────────────────────────────────────────────────

bool OneWireDriver::handleRead(JsonObjectConst op, ExecContext& ctx) {
    int pin = op["pin"] | -1;
    if (pin < 0) {
        serialPrintln("[1-Wire] ONEWIRE_READ: missing 'pin'");
        return false;
    }

    uint8_t rom[8];
    int romLen = parseRom(op["rom"] | "", rom);
    if (romLen < 0) {
        serialPrintln("[1-Wire] ONEWIRE_READ: malformed 'rom' (need 16 hex chars)");
        return false;
    }

    bool        parasite   = op["parasite"]   | false;
    uint32_t    convertMs  = op["convert_ms"] | (uint32_t)ENGINE_ONEWIRE_CONVERT_MS;
    const char* storeName  = op["store"]      | "result";

    ensureBus(pin);

    // ── Convert T ────────────────────────────────────────────────────────────
    if (!bus_->reset()) {
        serialPrintf("[1-Wire] no presence pulse on pin %d — sensor connected?\n", pin);
        return false;
    }
    if (romLen == 8) bus_->select(rom); else bus_->skip();
    bus_->write(OW_CONVERT_T, parasite ? 1 : 0);

    if (parasite) {
        // Bus is held high to power the sensor — no read slots allowed, just
        // wait the full conversion time, then release the parasitic pull-up.
        delay(convertMs);
        bus_->depower();
    } else {
        // Externally powered: the DS18B20 sends 0 bits while the conversion is
        // running and 1 once it is done. Poll for that, with convertMs (+ a
        // small margin) as a hard ceiling so a dead sensor still returns.
        uint32_t deadline = millis() + convertMs + 100;
        while (millis() < deadline) {
            if (bus_->read_bit()) break;
            delay(10);
        }
    }

    // ── Read Scratchpad ─────────────────────────────────────────────────────
    if (!bus_->reset()) {
        serialPrintf("[1-Wire] no presence pulse before scratchpad read on pin %d\n", pin);
        return false;
    }
    if (romLen == 8) bus_->select(rom); else bus_->skip();
    bus_->write(OW_READ_SCRATCHPAD);

    uint8_t sp[OW_SCRATCHPAD_LEN];
    for (uint8_t i = 0; i < OW_SCRATCHPAD_LEN; i++) sp[i] = bus_->read();

    bool allSet = true;
    for (uint8_t i = 0; i < OW_SCRATCHPAD_LEN; i++)
        if (sp[i] != 0xFF) { allSet = false; break; }
    if (allSet) {
        serialPrintln("[1-Wire] scratchpad all 0xFF — bus stuck high / no sensor");
        return false;
    }

    uint8_t crc = OneWire::crc8(sp, 8);
    if (crc != sp[8]) {
        serialPrintf("[1-Wire] scratchpad CRC mismatch (got 0x%02X, want 0x%02X)\n", crc, sp[8]);
        return false;
    }

    String hex;
    char   hexBuf[8];
    for (uint8_t i = 0; i < OW_SCRATCHPAD_LEN; i++) {
        snprintf(hexBuf, sizeof(hexBuf), i == 0 ? "%02X" : " %02X", sp[i]);
        hex += hexBuf;
    }

    ctx.set(String(storeName), hex);
    serialPrintf("[1-Wire] pin %d → %s\n", pin, hex.c_str());
    return true;
}

// ── ONEWIRE_SEARCH ───────────────────────────────────────────────────────────

bool OneWireDriver::handleSearch(JsonObjectConst op, ExecContext& ctx) {
    int pin = op["pin"] | -1;
    if (pin < 0) {
        serialPrintln("[1-Wire] ONEWIRE_SEARCH: missing 'pin'");
        return false;
    }

    uint8_t     maxDevices = op["max"]   | OW_SEARCH_MAX_DEFAULT;
    const char* storeName  = op["store"] | "result";

    ensureBus(pin);
    bus_->reset_search();

    String  list;
    uint8_t rom[8];
    uint8_t found = 0;

    while (found < maxDevices && bus_->search(rom)) {
        // search() does not verify the ROM CRC (byte 7 over bytes 0-6) — skip
        // any device whose address came back corrupt rather than handing the
        // cloud a bad ROM to address later.
        if (OneWire::crc8(rom, 7) != rom[7]) {
            serialPrintln("[1-Wire] ONEWIRE_SEARCH: skipping device with bad ROM CRC");
            continue;
        }
        if (found > 0) list += ' ';
        appendRomHex(list, rom);
        found++;
    }

    // Empty bus is a valid answer (empty string), not an error — the caller
    // tells "no devices" apart from "device never replied" by whether a
    // response arrives at all.
    ctx.set(String(storeName), list);
    serialPrintf("[1-Wire] pin %d: found %u device(s) → %s\n", pin, found, list.c_str());
    return true;
}
