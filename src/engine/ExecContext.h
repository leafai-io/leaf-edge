#pragma once

#include <Arduino.h>
#include <map>

// Holds named variables set by ops (via "store") during one routine execution.
// Discarded after the routine completes.
struct ExecContext {
    std::map<String, String> vars;
    std::map<String, String> pubFields;  // collected by PUBLISH, flushed by SEND

    void        set(const String& name, const String& value) { vars[name] = value; }
    String      get(const String& name) const {
        auto it = vars.find(name);
        return it != vars.end() ? it->second : "";
    }
    bool        has(const String& name) const { return vars.count(name) > 0; }
};
