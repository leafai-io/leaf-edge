#pragma once

#include <ArduinoJson.h>
#include "ExecContext.h"

// Base interface for all hardware op drivers.
// Each driver owns its hardware state and registers the op names it handles.
class IOpDriver {
public:
    virtual ~IOpDriver() = default;
    virtual bool canHandle(const char* opName) const = 0;
    virtual bool execute(JsonObjectConst op, ExecContext& ctx) = 0;

protected:
    // Resolve a context variable by name from an op field.
    // Returns empty string if the variable is not set.
    static String resolveVar(JsonObjectConst op, const ExecContext& ctx, const char* field) {
        const char* varName = op[field] | "";
        if (strlen(varName) > 0 && ctx.has(String(varName)))
            return ctx.get(String(varName));
        return "";
    }
};
