#include "AppContext.h"
#include "Mcp9600.h"
#include "Ui.h"

#include <AppLocalisation.h>

#include <app/event.h>
#include <app/scheduler.h>
#include <lvgl_window_manager/window_manager.h>
#include <tactility/check.h>
#include <tactility/device.h>
#include <tactility/drivers/i2c_controller.h>
#include <tactility/freertos/task.h>
#include <tactility/log.h>

#include <cstddef>

namespace temptest {

namespace {

constexpr auto* TAG = "TempTest";
constexpr const char* APP_ID = "flowlab.temptest";

constexpr uint32_t SAMPLE_PERIOD_MS = 250;
constexpr uint32_t RETRY_PERIOD_MS = 1000;
constexpr uint32_t SENSOR_STACK_SIZE = 4096;
constexpr UBaseType_t SENSOR_PRIORITY = 4;
constexpr uint32_t MAX_CONSECUTIVE_FAILURES = 3;

constexpr size_t MAX_I2C_BUSES = 4;

struct BusScan {
    Device* buses[MAX_I2C_BUSES] = { nullptr };
    size_t count = 0;
};

const char* busName(const Device* bus) {
    return bus != nullptr && bus->name != nullptr ? bus->name : "?";
}

bool collectBus(Device* device, void* userData) {
    auto* scan = static_cast<BusScan*>(userData);
    if (device == nullptr || !device_is_ready(device)) return true;
    if (scan->count >= MAX_I2C_BUSES) return false;

    // Take a reference now: the device may disappear while the app is running.
    if (device_get(device) != ERROR_NONE) return true;
    scan->buses[scan->count++] = device;
    return scan->count < MAX_I2C_BUSES;
}

/**
 * Finds the I2C bus that carries the sensor. The board's external I2C header is i2c0,
 * but scanning by device type keeps this working on boards with more than one bus.
 */
Device* findSensorBus() {
    BusScan scan {};
    device_for_each_of_type(&I2C_CONTROLLER_TYPE, &scan, collectBus);

    if (scan.count == 0) {
        LOG_E(TAG, "No I2C controller available");
        return nullptr;
    }

    Device* identified = nullptr;
    Device* temperatureOnly = nullptr;
    Device* acknowledged = nullptr;

    for (size_t i = 0; i < scan.count; ++i) {
        Device* bus = scan.buses[i];

        Mcp9600 sensor(bus);
        uint16_t deviceId = 0;
        if (sensor.probe(deviceId)) {
            const uint8_t family = static_cast<uint8_t>(deviceId >> 8);
            LOG_I(TAG, "I2C bus %s: device 0x%04X at 0x%02X", busName(bus),
                static_cast<unsigned>(deviceId), static_cast<unsigned>(Mcp9600::ADDRESS));
            if (family == 0x40 || family == 0x41) {
                identified = bus;
                break;
            }
            LOG_W(TAG, "I2C bus %s: unexpected ID 0x%04X at 0x%02X", busName(bus),
                static_cast<unsigned>(deviceId), static_cast<unsigned>(Mcp9600::ADDRESS));
        } else if (temperatureOnly == nullptr) {
            float temperature = 0.0f;
            if (sensor.probeTemperature(temperature)) {
                temperatureOnly = bus;
                LOG_W(TAG, "I2C bus %s: ID register did not answer, but temperature register reads %.4f °C",
                    busName(bus), temperature);
            }
        }

        if (acknowledged == nullptr &&
            i2c_controller_has_device_at_address(bus, Mcp9600::ADDRESS, pdMS_TO_TICKS(50)) == ERROR_NONE) {
            acknowledged = bus;
        }
    }

    Device* selected = identified != nullptr ? identified
        : (temperatureOnly != nullptr ? temperatureOnly : acknowledged);
    if (selected == nullptr) {
        for (size_t i = 0; i < scan.count; ++i) {
            device_put(scan.buses[i]);
        }
        LOG_W(TAG, "MCP9600 not found at 0x%02X on any I2C bus", static_cast<unsigned>(Mcp9600::ADDRESS));
        return nullptr;
    }

    for (size_t i = 0; i < scan.count; ++i) {
        if (scan.buses[i] != selected) device_put(scan.buses[i]);
    }

    if (identified != nullptr) {
        LOG_I(TAG, "Using I2C bus %s (MCP9600 ID confirmed)", busName(selected));
    } else if (temperatureOnly != nullptr) {
        LOG_W(TAG, "Using I2C bus %s: ID register did not answer, temperature register responds",
            busName(selected));
    } else {
        LOG_W(TAG, "Address 0x%02X acknowledges on %s but no MCP9600 register answered; will keep retrying",
            static_cast<unsigned>(Mcp9600::ADDRESS), busName(selected));
    }
    return selected;
}

/** Sleeps at most `milliseconds`, waking early when the app asks the task to stop. */
bool sleepWhileRunning(Context* ctx, uint32_t milliseconds) {
    const TickType_t start = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(milliseconds);
    while (!ctx->stopRequested.load()) {
        if (xTaskGetTickCount() - start >= period) return true;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return false;
}

void sensorTaskMain(void* argument) {
    auto* ctx = static_cast<Context*>(argument);
    Mcp9600 sensor(ctx->i2cBus);

    bool ready = false;
    uint32_t failures = 0;

    while (!ctx->stopRequested.load()) {
        if (!ready) {
            ready = sensor.begin();
            if (!ready) {
                ctx->setSnapshot(false, 0.0f);
                if (!sleepWhileRunning(ctx, RETRY_PERIOD_MS)) break;
                continue;
            }
            failures = 0;
        }

        float temperature = 0.0f;
        if (sensor.readTemperature(temperature)) {
            ctx->setSnapshot(true, temperature);
            failures = 0;
        } else if (++failures >= MAX_CONSECUTIVE_FAILURES) {
            LOG_W(TAG, "MCP9600 read failed %u times, reinitializing", static_cast<unsigned>(failures));
            ctx->setSnapshot(false, 0.0f);
            ready = false;
            failures = 0;
        }

        if (!sleepWhileRunning(ctx, SAMPLE_PERIOD_MS)) break;
    }

    ctx->taskDone.store(true);
    vTaskDelete(nullptr);
}

bool startSensorTask(Context* ctx) {
    ctx->stopRequested.store(false);
    ctx->taskDone.store(false);

    if (xTaskCreate(sensorTaskMain, "temptest_sensor", SENSOR_STACK_SIZE, ctx, SENSOR_PRIORITY,
                    &ctx->sensorTask) != pdPASS) {
        ctx->sensorTask = nullptr;
        ctx->taskDone.store(true);
        LOG_E(TAG, "Failed to create the sensor task");
        return false;
    }
    return true;
}

/** Stops the sensor task and returns true when it confirmed it is gone. */
bool stopSensorTask(Context* ctx) {
    if (ctx->sensorTask == nullptr) return true;

    ctx->stopRequested.store(true);
    for (int i = 0; i < 100 && !ctx->taskDone.load(); ++i) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    ctx->sensorTask = nullptr;

    if (!ctx->taskDone.load()) {
        LOG_E(TAG, "Sensor task did not stop in time");
        return false;
    }
    return true;
}

} // namespace

} // namespace temptest

extern "C" {

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    using namespace temptest;

    AppL10nScope l10n(APP_ID);

    Context ctx {};
    ctx.appInstanceId = app_scheduler_current_app_id();

    ctx.snapshotMutex = xSemaphoreCreateMutex();
    if (ctx.snapshotMutex == nullptr) {
        LOG_E(TAG, "Failed to create the snapshot mutex");
        return 1;
    }

    ctx.i2cBus = findSensorBus();
    if (ctx.i2cBus != nullptr) {
        startSensorTask(&ctx);
    }

    struct TaskEventGroup eventGroup {};
    task_event_group_construct(&eventGroup);
    struct AppEventSubscription subscription {};
    check(app_event_subscribe(&subscription, &eventGroup) == ERROR_NONE);

    WindowId window = window_manager_create_ext(ctx.appInstanceId, createWidgets, destroyWidgets, &ctx);

    bool shouldClose = false;
    while (!shouldClose) {
        task_event_group_wait_any(&eventGroup, nullptr, portMAX_DELAY);

        struct AppEvent event {};
        while (app_event_poll(&subscription, &event) == ERROR_NONE) {
            if (event.type == APP_EVENT_CLOSE) {
                shouldClose = true;
                break;
            }
        }
    }

    window_manager_remove(window);

    const bool sensorStopped = stopSensorTask(&ctx);
    if (sensorStopped) {
        if (ctx.i2cBus != nullptr) {
            device_put(ctx.i2cBus);
            ctx.i2cBus = nullptr;
        }
        if (ctx.snapshotMutex != nullptr) {
            vSemaphoreDelete(ctx.snapshotMutex);
            ctx.snapshotMutex = nullptr;
        }
    }

    check(app_event_unsubscribe(&subscription) == ERROR_NONE);
    task_event_group_destruct(&eventGroup);

    return 0;
}

} // extern "C"
