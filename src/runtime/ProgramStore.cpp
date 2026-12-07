#include "ProgramStore.h"
#include <Preferences.h>
#include "../../config.h"
#include "../diagnostics/SerialLock.h"

ProgramStore::ProgramStore() : doc_(NVS_MAX_PROGRAM_SIZE), hasProgram_(false) {}
ProgramStore::~ProgramStore() {}

bool ProgramStore::load() {
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, true)) return false;
    String json = p.getString(NVS_KEY_PROGRAM, "");
    p.end();

    if (json.isEmpty()) return false;

    doc_.clear();
    DeserializationError err = deserializeJson(doc_, json);
    if (err != DeserializationError::Ok) {
        serialPrintf("[ProgramStore] JSON parse error: %s\n", err.c_str());
        hasProgram_ = false;
        return false;
    }

    // Minimal validation: must have "routines" and "schedule"
    if (!doc_.containsKey("routines") || !doc_.containsKey("schedule")) {
        serialPrintln("[ProgramStore] Missing 'routines' or 'schedule' key");
        hasProgram_ = false;
        return false;
    }

    hasProgram_ = true;
    serialPrintf("[ProgramStore] Loaded program (%u bytes)\n", json.length());
    return true;
}

bool ProgramStore::save(const String& programJson) {
    if (programJson.length() > NVS_MAX_PROGRAM_SIZE) {
        serialPrintf("[ProgramStore] Program too large: %u > %u bytes\n",
                      programJson.length(), NVS_MAX_PROGRAM_SIZE);
        return false;
    }

    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return false;
    bool ok = p.putString(NVS_KEY_PROGRAM, programJson);
    p.end();

    if (!ok) {
        serialPrintln("[ProgramStore] NVS write failed");
        return false;
    }

    // Re-parse into our document
    doc_.clear();
    DeserializationError err = deserializeJson(doc_, programJson);
    hasProgram_ = (err == DeserializationError::Ok);
    serialPrintf("[ProgramStore] Saved program (%u bytes)\n", programJson.length());
    return hasProgram_;
}

bool ProgramStore::clear() {
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return false;
    bool ok = p.remove(NVS_KEY_PROGRAM);
    p.end();
    doc_.clear();
    hasProgram_ = false;
    return ok;
}
