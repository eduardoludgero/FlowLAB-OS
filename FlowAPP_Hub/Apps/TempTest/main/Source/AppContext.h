#pragma once

#include <app/instance.h>
#include <lvgl/lvgl.h>
#include <tactility/device.h>
#include <tactility/freertos/freertos.h>
#include <tactility/freertos/semphr.h>
#include <tactility/freertos/task.h>

#include <atomic>
#include <cstdint>

namespace temptest {

/**
 * State shared by the app task, the sensor task and the LVGL task.
 *
 * The temperature snapshot is protected by `snapshotMutex`; the two atomics carry the
 * stop handshake. The `lv_obj_t*`/`lv_timer_t*` fields belong to the LVGL task only.
 */
struct Context {
    AppInstanceId appInstanceId {};
    lv_obj_t* textarea = nullptr;
    lv_timer_t* timer = nullptr;
    Device* i2cBus = nullptr;
    TaskHandle_t sensorTask = nullptr;
    SemaphoreHandle_t snapshotMutex = nullptr;
    std::atomic<bool> stopRequested { false };
    std::atomic<bool> taskDone { true };
    float temperatureC = 0.0f;
    bool valid = false;

    /** Called by the sensor task. Never blocks the caller for long. */
    void setSnapshot(bool ok, float value) {
        if (snapshotMutex == nullptr) return;
        if (xSemaphoreTake(snapshotMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            valid = ok;
            temperatureC = value;
            xSemaphoreGive(snapshotMutex);
        }
    }

    /** Called by the LVGL task. Non-blocking so a slow sensor task cannot stall the UI. */
    bool getSnapshot(bool& ok, float& value) {
        if (snapshotMutex == nullptr) return false;
        if (xSemaphoreTake(snapshotMutex, 0) != pdTRUE) return false;
        ok = valid;
        value = temperatureC;
        xSemaphoreGive(snapshotMutex);
        return true;
    }
};

} // namespace temptest
