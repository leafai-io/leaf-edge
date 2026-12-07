#include "ExecutionEngine.h"
#include "../../config.h"

ExecutionEngine::ExecutionEngine()
    : programDoc_(NVS_MAX_PROGRAM_SIZE)
    , hasProgram_(false) {
    engineMutex_ = xSemaphoreCreateMutex();
}

ExecutionEngine::~ExecutionEngine() {
    for (IOpDriver* d : drivers_) delete d;
    vSemaphoreDelete(engineMutex_);
}

// ── Driver registry ───────────────────────────────────────────────────────────

void ExecutionEngine::registerDriver(IOpDriver* driver) {
    drivers_.push_back(driver);
}

// ── Program loading ───────────────────────────────────────────────────────────

bool ExecutionEngine::loadProgram(const DynamicJsonDocument& doc) {
    Lock lock(engineMutex_);
    if (!doc.containsKey("routines") || !doc.containsKey("schedule")) {
        if (logger_) logger_->warning("Engine", "Invalid program: missing 'routines' or 'schedule'");
        return false;
    }

    programDoc_ = doc;
    hasProgram_ = true;
    schedule_.clear();

    JsonArrayConst sched = doc["schedule"].as<JsonArrayConst>();
    for (JsonObjectConst entry : sched) {
        const char* name    = entry["routine"] | (const char*)nullptr;
        uint32_t    ivl     = entry["interval_ms"] | 0u;
        const char* timeStr = entry["time"]         | (const char*)nullptr;

        if (!name) {
            if (logger_) logger_->warning("Engine", "Skipping schedule entry: missing 'routine'");
            continue;
        }
        if (ivl == 0 && !timeStr) {
            if (logger_) logger_->warning("Engine", "Skipping schedule entry: need 'interval_ms' or 'time'");
            continue;
        }
        if (!programDoc_["routines"].containsKey(name)) {
            if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "Schedule references unknown routine '%s'", name);
            continue;
        }

        if (timeStr) {
            int32_t tz = entry["timezone"] | 0;
            schedule_.push_back({ String(name), 0, String(timeStr), tz, 0 });
            if (logger_) logger_->logf(LogLevel::INFO, "Engine", "Schedule: '%s' at %s (tz=%+ds)", name, timeStr, tz);
        } else {
            // Default = ivl (not 0!) — reproduces "first run after a full
            // interval" when offset_ms is absent from the JSON, see ScheduleEntry.
            uint32_t offsetMs = entry["offset_ms"] | ivl;
            schedule_.push_back({ String(name), ivl, "", 0, offsetMs });
            if (offsetMs == ivl) {
                if (logger_) logger_->logf(LogLevel::INFO, "Engine", "Schedule: '%s' every %ums", name, ivl);
            } else {
                if (logger_) logger_->logf(LogLevel::INFO, "Engine", "Schedule: '%s' every %ums (first run after %ums)", name, ivl, offsetMs);
            }
        }
    }

    if (logger_) logger_->logf(LogLevel::INFO, "Engine", "Program loaded: %u routines scheduled", (unsigned)schedule_.size());
    return true;
}

// ── Routine execution ─────────────────────────────────────────────────────────

bool ExecutionEngine::executeRoutine(const String& name) {
    Lock lock(engineMutex_);
    if (!hasProgram_) return false;

    if (!programDoc_["routines"].containsKey(name.c_str())) {
        if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "Unknown routine: %s", name.c_str());
        return false;
    }

    JsonArrayConst ops = programDoc_["routines"][name.c_str()].as<JsonArrayConst>();
    ExecContext ctx;
    uint8_t opIndex = 0;

    for (JsonVariantConst v : ops) {
        if (!dispatchOp(v.as<JsonObjectConst>(), ctx)) {
            if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "Routine '%s' aborted at op[%u]", name.c_str(), opIndex);
            return false;
        }
        if (++opIndex >= ENGINE_MAX_OPS) {
            if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "Op limit reached in routine '%s'", name.c_str());
            break;
        }
    }
    return true;
}

bool ExecutionEngine::executeOps(JsonArrayConst ops) {
    Lock lock(engineMutex_);
    ExecContext ctx;
    uint8_t opIndex = 0;
    if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "executeOps: %u op(s)", (unsigned)ops.size());
    for (JsonVariantConst v : ops) {
        JsonObjectConst op = v.as<JsonObjectConst>();
        if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "op[%u]: %s", opIndex, op["op"] | "?");
        if (!dispatchOp(op, ctx)) {
            if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "exec aborted at op[%u]", opIndex);
            return false;
        }
        if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "op[%u] done", opIndex);
        if (++opIndex >= ENGINE_MAX_OPS) break;
    }
    if (logger_) logger_->debug("Engine", "executeOps complete");
    return true;
}

// ── Op dispatch ───────────────────────────────────────────────────────────────

bool ExecutionEngine::dispatchOp(JsonObjectConst op, ExecContext& ctx) {
    const char* opName = op["op"] | "";

    // Logic ops — handled internally, no hardware
    if      (strcmp(opName, "WAIT")        == 0) return opWait      (op, ctx);
    else if (strcmp(opName, "IF")          == 0) return opIF        (op, ctx);
    else if (strcmp(opName, "PUBLISH")     == 0) return opPublish   (op, ctx);
    else if (strcmp(opName, "SEND")        == 0) return opSend      (op, ctx);
    else if (strcmp(opName, "PARSE_BYTES")  == 0) return opParseBytes (op, ctx);
    else if (strcmp(opName, "PARSE_SDI12") == 0) return opParseSDI12(op, ctx);

    // Hardware ops — routed to registered drivers
    for (IOpDriver* driver : drivers_) {
        if (driver->canHandle(opName))
            return driver->execute(op, ctx);
    }

    if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "Unknown op: %s", opName);
    return false;
}

// ── Logic ops ─────────────────────────────────────────────────────────────────

bool ExecutionEngine::opWait(JsonObjectConst op, ExecContext& ctx) {
    uint32_t ms = (uint32_t)(op["ms"] | 0.0f);
    if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "WAIT: %u ms", ms);
    if (ms > 0) delay(ms);
    return true;
}

bool ExecutionEngine::opPublish(JsonObjectConst op, ExecContext& ctx) {
    const char* field  = op["field"]  | "value";
    const char* source = op["source"] | "";

    String value;
    if (strlen(source) > 0 && ctx.has(String(source))) {
        value = ctx.get(String(source));
    } else {
        value = op["value"].as<String>();
    }

    ctx.pubFields[String(field)] = value;
    if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "PUBLISH: %s = %s", field, value.c_str());
    return true;
}

bool ExecutionEngine::opSend(JsonObjectConst op, ExecContext& ctx) {
    if (!publishCb_) {
        if (logger_) logger_->warning("Engine", "SEND: no publish callback set");
        return false;
    }

    if (strcmp(op["type"] | "", "response") == 0) {
        if (responseTopic_.isEmpty()) {
            if (logger_) logger_->warning("Engine", "SEND response: no response topic set");
            return false;
        }
        DynamicJsonDocument resp(512);
        resp["success"] = true;
        resp["message"] = "OK";
        for (auto& kv : ctx.pubFields) {
            char* end;
            double num = strtod(kv.second.c_str(), &end);
            if (end != kv.second.c_str() && *end == '\0' && !kv.second.isEmpty())
                resp[kv.first] = num;
            else
                resp[kv.first] = kv.second;
        }
        resp["ts"] = millis();
        String json;
        serializeJson(resp, json);
        bool ok = publishCb_(responseTopic_, json);
        if (!ok && logger_) logger_->warning("Engine", "SEND response: MQTT disconnected");
        return ok;
    }

    if (ctx.pubFields.empty()) {
        if (logger_) logger_->debug("Engine", "SEND: nothing collected");
        return true;
    }

    const char* topicOverride = op["topic"] | "";
    String topic = strlen(topicOverride) > 0 ? String(topicOverride) : dataTopic_;

    DynamicJsonDocument payload(1024);
    for (auto& kv : ctx.pubFields) {
        char* end;
        double num = strtod(kv.second.c_str(), &end);
        if (end != kv.second.c_str() && *end == '\0' && !kv.second.isEmpty())
            payload[kv.first] = num;
        else
            payload[kv.first] = kv.second;
    }
    payload["ts"] = millis();

    String json;
    serializeJson(payload, json);
    if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "SEND: %u field(s) -> %s", (unsigned)ctx.pubFields.size(), topic.c_str());

    bool ok = publishCb_(topic, json);
    if (!ok && logger_) logger_->warning("Engine", "SEND failed (MQTT disconnected?)");
    return ok;
}

bool ExecutionEngine::opIF(JsonObjectConst op, ExecContext& ctx) {
    const char* source = op["source"] | "";
    if (!strlen(source)) {
        if (logger_) logger_->warning("Engine", "IF: missing 'source'");
        return false;
    }

    String valStr = ctx.get(String(source));
    float  lhs    = valStr.toFloat();
    bool   condition = false;
    bool   hasOp    = false;

    if      (op.containsKey("lt"))  { condition = lhs <  op["lt"] .as<float>(); hasOp = true; }
    else if (op.containsKey("gt"))  { condition = lhs >  op["gt"] .as<float>(); hasOp = true; }
    else if (op.containsKey("lte")) { condition = lhs <= op["lte"].as<float>(); hasOp = true; }
    else if (op.containsKey("gte")) { condition = lhs >= op["gte"].as<float>(); hasOp = true; }
    else if (op.containsKey("eq"))  {
        if (op["eq"].is<const char*>()) condition = valStr == op["eq"].as<const char*>();
        else                            condition = lhs    == op["eq"].as<float>();
        hasOp = true;
    }
    else if (op.containsKey("ne"))  {
        if (op["ne"].is<const char*>()) condition = valStr != op["ne"].as<const char*>();
        else                            condition = lhs    != op["ne"].as<float>();
        hasOp = true;
    }

    if (!hasOp) {
        if (logger_) logger_->warning("Engine", "IF: no operator (lt/gt/lte/gte/eq/ne)");
        return false;
    }

    if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "IF: %s=%.4f -> %s", source, lhs, condition ? "true" : "false");

    const char* branch = condition ? "then" : "else";
    if (!op.containsKey(branch)) return true;

    JsonArrayConst ops = op[branch].as<JsonArrayConst>();
    uint8_t idx = 0;
    for (JsonVariantConst v : ops) {
        if (!dispatchOp(v.as<JsonObjectConst>(), ctx)) {
            if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "IF '%s'-branch aborted at op[%u]", branch, idx);
            return false;
        }
        idx++;
    }
    return true;
}

// ── PARSE_BYTES ───────────────────────────────────────────────────────────────

bool ExecutionEngine::opParseBytes(JsonObjectConst op, ExecContext& ctx) {
    const char* source = op["source"] | "raw";
    String hexStr = ctx.get(String(source));

    if (hexStr.isEmpty()) {
        if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "PARSE_BYTES: source '%s' is empty", source);
        return false;
    }

    uint8_t bytes[256];
    size_t  byteCount = hexStringToBytes(hexStr, bytes, sizeof(bytes));

    if (byteCount == 0) {
        if (logger_) logger_->warning("Engine", "PARSE_BYTES: failed to parse hex string");
        return false;
    }
    if (!op["fields"].is<JsonArrayConst>()) {
        if (logger_) logger_->warning("Engine", "PARSE_BYTES: missing 'fields' array");
        return false;
    }

    for (JsonVariantConst fieldVar : op["fields"].as<JsonArrayConst>()) {
        JsonObjectConst f = fieldVar.as<JsonObjectConst>();

        const char* name   = f["name"]     | "";
        uint8_t     offset = f["offset"]   | 0;
        uint8_t     length = f["length"]   | 1;
        const char* type   = f["type"]     | "uint8";
        float       scale  = f["scale"]    | 1.0f;
        float       addend = f["add"]      | 0.0f;
        int         dec    = f["decimals"] | 2;

        if (!strlen(name)) continue;
        if ((size_t)(offset + length) > byteCount) {
            if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "PARSE_BYTES: field '%s' out of bounds", name);
            continue;
        }

        double raw = 0;
        if      (strcmp(type, "uint8")    == 0) raw = bytes[offset];
        else if (strcmp(type, "int8")     == 0) raw = (int8_t)bytes[offset];
        else if (strcmp(type, "uint16_le")== 0) raw = (uint16_t)(bytes[offset] | ((uint16_t)bytes[offset+1] << 8));
        else if (strcmp(type, "uint16_be")== 0) raw = (uint16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset+1]);
        else if (strcmp(type, "int16_le") == 0) raw = (int16_t)(bytes[offset] | ((uint16_t)bytes[offset+1] << 8));
        else if (strcmp(type, "int16_be") == 0) raw = (int16_t)(((uint16_t)bytes[offset] << 8) | bytes[offset+1]);
        else { if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "PARSE_BYTES: unknown type '%s'", type); continue; }

        double value = raw * (double)scale + (double)addend;
        char   buf[32];
        dtostrf(value, 1, dec, buf);
        ctx.set(String(name), String(buf));
        if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "PARSE_BYTES: %s = %s", name, buf);
    }

    return true;
}

// ── PARSE_SDI12 ───────────────────────────────────────────────────────────────

bool ExecutionEngine::opParseSDI12(JsonObjectConst op, ExecContext& ctx) {
    const char* source = op["source"] | "result";
    const char* format = op["format"] | "";
    String str = ctx.get(String(source));

    if (str.isEmpty()) {
        if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "PARSE_SDI12: source '%s' is empty", source);
        return false;
    }

    // ── ack: atttnn ──────────────────────────────────────────────────────────
    if (strcmp(format, "ack") == 0) {
        if (str.length() < 6) {
            if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "PARSE_SDI12: ack response too short: '%s'", str.c_str());
            return false;
        }
        const char* secondsKey = op["seconds"] | "";
        const char* countKey   = op["count"]   | "";
        if (strlen(secondsKey)) {
            String v = str.substring(1, 4);
            ctx.set(String(secondsKey), v);
            if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "PARSE_SDI12 ack: %s = %s", secondsKey, v.c_str());
        }
        if (strlen(countKey)) {
            String v = str.substring(4, 6);
            ctx.set(String(countKey), v);
            if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "PARSE_SDI12 ack: %s = %s", countKey, v.c_str());
        }
        return true;
    }

    // ── data: a+v1+v2-v3... ──────────────────────────────────────────────────
    if (strcmp(format, "data") == 0) {
        if (!op["fields"].is<JsonArrayConst>()) {
            if (logger_) logger_->warning("Engine", "PARSE_SDI12: missing 'fields' array");
            return false;
        }

        // Split on +/- (each sign belongs to its value), skip address char at [0]
        std::vector<String> values;
        int len = str.length();
        int i   = 1;
        while (i < len) {
            if (str[i] == '+' || str[i] == '-') {
                int start = i++;
                while (i < len && str[i] != '+' && str[i] != '-') i++;
                values.push_back(str.substring(start, i));
            } else {
                i++;
            }
        }

        for (JsonVariantConst fv : op["fields"].as<JsonArrayConst>()) {
            JsonObjectConst f    = fv.as<JsonObjectConst>();
            const char*     name = f["name"]     | "";
            int             idx  = f["index"]    | -1;
            float           scl  = f["scale"]    | 1.0f;
            float           add  = f["add"]      | 0.0f;
            int             dec  = f["decimals"] | 2;

            if (!strlen(name) || idx < 0) continue;
            if ((size_t)idx >= values.size()) {
                if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "PARSE_SDI12: index %d out of range (%u values)",
                                            idx, (unsigned)values.size());
                continue;
            }

            double val = atof(values[idx].c_str()) * (double)scl + (double)add;
            char   buf[32];
            dtostrf(val, 1, dec, buf);
            ctx.set(String(name), String(buf));
            if (logger_) logger_->logf(LogLevel::DEBUG, "Engine", "PARSE_SDI12 data: %s = %s", name, buf);
        }
        return true;
    }

    if (logger_) logger_->logf(LogLevel::WARNING, "Engine", "PARSE_SDI12: unknown format '%s' (use 'ack' or 'data')", format);
    return false;
}

size_t ExecutionEngine::hexStringToBytes(const String& hex, uint8_t* out, size_t maxLen) {
    size_t count = 0;
    int    len   = hex.length();
    int    i     = 0;

    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };

    while (i < len && count < maxLen) {
        while (i < len && (hex[i] == ' ' || hex[i] == ':')) i++;
        if (i + 1 >= len) break;
        int h = hexVal(hex[i]);
        int l = hexVal(hex[i + 1]);
        i += 2;
        if (h < 0 || l < 0) break;
        out[count++] = (uint8_t)((h << 4) | l);
    }

    return count;
}
