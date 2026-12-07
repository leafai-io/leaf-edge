#pragma once

#include <Arduino.h>
#include "../EdgeTypes.h"

class Logger {
public:
    Logger();
    ~Logger();

    bool initialize(LogLevel level = LogLevel::INFO, bool enableSerial = true);

    void setLogLevel(LogLevel level) { logLevel_ = level; }
    LogLevel getLogLevel() const { return logLevel_; }

    void log(LogLevel level, const String& tag, const String& message);
    void logf(LogLevel level, const String& tag, const char* format, ...);

    void trace(const String& tag, const String& msg)   { log(LogLevel::TRACE,   tag, msg); }
    void debug(const String& tag, const String& msg)   { log(LogLevel::DEBUG,   tag, msg); }
    void info(const String& tag, const String& msg)    { log(LogLevel::INFO,    tag, msg); }
    void warning(const String& tag, const String& msg) { log(LogLevel::WARNING, tag, msg); }
    void error(const String& tag, const String& msg)   { log(LogLevel::ERROR,   tag, msg); }
    void fatal(const String& tag, const String& msg)   { log(LogLevel::FATAL,   tag, msg); }

    static String levelToString(LogLevel level);
    static LogLevel stringToLevel(const String& levelStr);

private:
    LogLevel logLevel_;
    bool serialEnabled_;
    bool timestampEnabled_;
    bool colorEnabled_;

    String formatMessage(LogLevel level, const String& tag, const String& message);
    String getTimestamp();
    String getColorCode(LogLevel level);
};
