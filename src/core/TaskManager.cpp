#include "TaskManager.h"
#include <algorithm>

TaskManager::TaskManager() : lastUpdate_(0) {
    mutex_ = xSemaphoreCreateMutex();
}
TaskManager::~TaskManager() {
    tasks_.clear();
    vSemaphoreDelete(mutex_);
}

bool TaskManager::initialize() {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    tasks_.clear();
    lastUpdate_ = millis();
    xSemaphoreGive(mutex_);
    return true;
}

void TaskManager::update() {
    xSemaphoreTake(mutex_, portMAX_DELAY);

    uint32_t now = millis();

    std::sort(tasks_.begin(), tasks_.end(), [](const Task& a, const Task& b) {
        return static_cast<int>(a.priority) > static_cast<int>(b.priority);
    });

    for (auto& task : tasks_) {
        if (task.enabled && (now - task.lastExecution >= task.interval)) {
            executeTask(task);
        }
    }

    removeCompletedTasks();
    lastUpdate_ = now;

    xSemaphoreGive(mutex_);
}

size_t TaskManager::addTask(const String& name, std::function<void()> callback,
                            uint32_t interval, TaskPriority priority, bool oneShot,
                            uint32_t offsetMs) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    tasks_.emplace_back(name, callback, interval, priority, oneShot);

    // Ohne explizites offsetMs: effectiveOffset = interval, macht lastExecution
    // unten zu millis() — erste Ausführung nach vollem interval (bisheriges
    // Verhalten, unverändert für alle Aufrufer, die offsetMs nicht angeben).
    // Mit offsetMs: erste Ausführung nach offsetMs statt nach interval, jede
    // weitere bleibt im normalen interval-Takt (siehe executeTask(), setzt
    // lastExecution = tatsächliche Feuerzeit, kein Drift).
    uint32_t effectiveOffset = (offsetMs == NO_OFFSET) ? interval : offsetMs;
    if (interval > 0 && effectiveOffset >= interval) effectiveOffset %= interval;
    tasks_.back().lastExecution = millis() - interval + effectiveOffset;

    size_t id = tasks_.size() - 1;
    xSemaphoreGive(mutex_);
    return id;
}

bool TaskManager::removeTask(size_t id) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    bool ok = false;
    if (id < tasks_.size()) {
        tasks_.erase(tasks_.begin() + id);
        ok = true;
    }
    xSemaphoreGive(mutex_);
    return ok;
}

bool TaskManager::setTaskEnabled(size_t id, bool enabled) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    bool ok = false;
    if (id < tasks_.size()) {
        tasks_[id].enabled = enabled;
        ok = true;
    }
    xSemaphoreGive(mutex_);
    return ok;
}

bool TaskManager::setTaskInterval(size_t id, uint32_t newInterval) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    bool ok = false;
    if (id < tasks_.size()) {
        tasks_[id].interval = newInterval;
        ok = true;
    }
    xSemaphoreGive(mutex_);
    return ok;
}

void TaskManager::removeTasksByPrefix(const String& prefix) {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    tasks_.erase(
        std::remove_if(tasks_.begin(), tasks_.end(), [&](const Task& t) {
            return t.name.startsWith(prefix);
        }),
        tasks_.end()
    );
    xSemaphoreGive(mutex_);
}

void TaskManager::resetTimers() {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    uint32_t now = millis();
    for (auto& t : tasks_) t.lastExecution = now;
    lastUpdate_ = now;
    xSemaphoreGive(mutex_);
}

void TaskManager::pauseAll() {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    for (auto& t : tasks_) t.enabled = false;
    xSemaphoreGive(mutex_);
}

void TaskManager::resumeAll() {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    uint32_t now = millis();
    for (auto& t : tasks_) t.enabled = true;
    for (auto& t : tasks_) t.lastExecution = now;
    lastUpdate_ = now;
    xSemaphoreGive(mutex_);
}

void TaskManager::executeTask(Task& task) {
    uint32_t start = millis();
    try {
        task.callback();
    } catch (...) {}
    task.lastExecution = start;
    if (task.oneShot) task.enabled = false;
}

size_t TaskManager::getTaskCount() const {
    xSemaphoreTake(mutex_, portMAX_DELAY);
    size_t n = tasks_.size();
    xSemaphoreGive(mutex_);
    return n;
}

void TaskManager::removeCompletedTasks() {
    tasks_.erase(
        std::remove_if(tasks_.begin(), tasks_.end(),
            [](const Task& t) { return t.oneShot && !t.enabled; }),
        tasks_.end()
    );
}
