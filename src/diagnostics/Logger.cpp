#include "Logger.h"
#include "SerialLock.h"
#include <stdarg.h>

Logger::Logger()
    : logLevel_(LogLevel::INFO)
    , serialEnabled_(false)
    , timestampEnabled_(true)
    , colorEnabled_(true) {}

Logger::~Logger() {}

bool Logger::initialize(LogLevel level, bool enableSerial) {
    logLevel_      = level;
    serialEnabled_ = enableSerial;

    if (serialEnabled_ && !Serial) {
        Serial.begin(115200);
        delay(100);
    }
    return true;
}

void Logger::log(LogLevel level, const String& tag, const String& message) {
    if (level < logLevel_ || !serialEnabled_) return;
    String line = formatMessage(level, tag, message);
    SerialLock lock;
    Serial.println(line);
}

void Logger::logf(LogLevel level, const String& tag, const char* format, ...) {
    if (level < logLevel_) return;
    char buf[512];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);
    log(level, tag, String(buf));
}

String Logger::levelToString(LogLevel level) {
    switch (level) {
        case LogLevel::TRACE:   return "TRACE";
        case LogLevel::DEBUG:   return "DEBUG";
        case LogLevel::INFO:    return "INFO ";
        case LogLevel::WARNING: return "WARN ";
        case LogLevel::ERROR:   return "ERROR";
        case LogLevel::FATAL:   return "FATAL";
        default:                return "?????";
    }
}

LogLevel Logger::stringToLevel(const String& levelStr) {
    String u = levelStr; u.toUpperCase();
    if (u == "TRACE")                    return LogLevel::TRACE;
    if (u == "DEBUG")                    return LogLevel::DEBUG;
    if (u == "INFO")                     return LogLevel::INFO;
    if (u == "WARNING" || u == "WARN")   return LogLevel::WARNING;
    if (u == "ERROR")                    return LogLevel::ERROR;
    if (u == "FATAL")                    return LogLevel::FATAL;
    return LogLevel::INFO;
}

String Logger::formatMessage(LogLevel level, const String& tag, const String& message) {
    String out;
    if (colorEnabled_) out += getColorCode(level);
    if (timestampEnabled_) out += "[" + getTimestamp() + "] ";
    out += "[" + levelToString(level) + "] ";
    out += "[" + tag + "] ";
    out += message;
    if (colorEnabled_) out += "\033[0m";
    return out;
}

String Logger::getTimestamp() {
    uint32_t ms  = millis();
    uint32_t s   = ms / 1000;
    uint32_t m   = s / 60;
    uint32_t h   = m / 60;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02u:%02u:%02u.%03u",
             (unsigned)(h % 24), (unsigned)(m % 60),
             (unsigned)(s % 60), (unsigned)(ms % 1000));
    return String(buf);
}

String Logger::getColorCode(LogLevel level) {
    switch (level) {
        case LogLevel::TRACE:   return "\033[37m";
        case LogLevel::DEBUG:   return "\033[36m";
        case LogLevel::INFO:    return "\033[32m";
        case LogLevel::WARNING: return "\033[33m";
        case LogLevel::ERROR:   return "\033[31m";
        case LogLevel::FATAL:   return "\033[35m";
        default:                return "";
    }
}
