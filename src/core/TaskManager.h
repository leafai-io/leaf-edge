#pragma once

#include <Arduino.h>
#include <functional>
#include <vector>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "../EdgeTypes.h"

struct Task {
    String name;
    std::function<void()> callback;
    uint32_t interval;
    uint32_t lastExecution;
    TaskPriority priority;
    bool enabled;
    bool oneShot;

    Task(const String& n, std::function<void()> cb, uint32_t ivl,
         TaskPriority prio = TaskPriority::NORMAL, bool once = false)
        : name(n), callback(cb), interval(ivl)
        // Reiner Platzhalter — TaskManager::addTask() setzt lastExecution direkt
        // nach der Konstruktion auf den korrekten Wert (siehe dort). Die Task
        // selbst kennt keine Zeit-Semantik, das bleibt Verantwortung von addTask().
        , lastExecution(0), priority(prio), enabled(true), oneShot(once) {}
};

class TaskManager {
public:
    // Sentinel für addTask()'s offsetMs-Parameter: "kein explizites Offset
    // angegeben". 0 ist selbst ein gültiger, gewollter Offset-Wert (sofortige
    // erste Ausführung), kann also nicht als "nicht gesetzt"-Marker dienen.
    static constexpr uint32_t NO_OFFSET = UINT32_MAX;

    TaskManager();
    ~TaskManager();

    bool   initialize();
    void   update();

    // offsetMs (falls != NO_OFFSET) bestimmt, nach wie vielen ms ab Registrierung
    // die ERSTE Ausführung erfolgt; alle folgenden bleiben im normalen
    // interval-Takt. Ohne offsetMs (Default) bleibt es beim bisherigen
    // Verhalten: erste Ausführung nach vollem interval — siehe addTask()-
    // Implementierung für die genaue Berechnung und wieso das rückwärts-
    // kompatibel ist.
    size_t addTask(const String& name, std::function<void()> callback,
                   uint32_t interval, TaskPriority priority = TaskPriority::NORMAL,
                   bool oneShot = false, uint32_t offsetMs = NO_OFFSET);

    bool   removeTask(size_t id);
    bool   setTaskEnabled(size_t id, bool enabled);
    bool   setTaskInterval(size_t id, uint32_t newInterval);

    // Remove all tasks whose name starts with a given prefix — used to
    // tear down old scheduled routines before loading a new program.
    void   removeTasksByPrefix(const String& prefix);

    size_t getTaskCount() const;
    void   resetTimers();
    void   pauseAll();
    void   resumeAll();

private:
    // Per docs/freertos-migration-plan.md, this will stop being a single shared
    // singleton: NetTask and EngineTask will each own a private TaskManager
    // instance for their own sub-tasks instead of one list touched by both.
    // Until then, mutex_ guards tasks_: as of Phase 2, MQTT command dispatch
    // (runtime:configure/clear, on NetTask) can add/remove tasks concurrently
    // with the main-loop thread iterating them in update().
    std::vector<Task> tasks_;
    uint32_t lastUpdate_;
    mutable SemaphoreHandle_t mutex_;

    void executeTask(Task& task);
    void removeCompletedTasks();
};
