#pragma once

#include "Types.h"
#include "SensorAds1261.h"
#include "Plot.h"
#include "CsvWriter.h"

#include <app/scheduler.h>
#include <lvgl/lvgl.h>
#include <lvgl_window_manager/window_manager.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace celulacarga {

/**
 * App state, owned by main() and passed as the window's user_data.
 *
 * The whole acquisition/plot/UI pipeline runs on the LVGL task (via a refresh timer);
 * only the CSV flash writes are deferred to the kernel's file_ops task. There is therefore
 * no shared state that needs locking.
 */
struct Context {
    AppInstanceId appInstanceId = 0;
    WindowId window = 0;
    char dataDirectory[192] = "";

    // ── Navigation ────────────────────────────────────────────────────────────
    View view = View::ModeSelection;
    AccessMode mode = AccessMode::Student;
    AssayType assay = AssayType::Traction;
    std::string email;

    // ── Acquisition ───────────────────────────────────────────────────────────
    size_t rateIndex = SensorAds1261::DEFAULT_RATE_INDEX;
    bool running = false;
    float elapsedSec = 0.0f;
    float nextSampleTime = 0.0f;
    uint32_t lastTickMs = 0;
    uint32_t lastFlushMs = 0;
    Sample lastSample{};

    // ── Subsystems ────────────────────────────────────────────────────────────
    SensorAds1261 sensor;
    Plot plot;
    CsvWriter csv;

    // ── Widgets (NULL while the window has no live widgets) ──────────────────
    lv_obj_t* root = nullptr;
    lv_obj_t* toolbar = nullptr;
    lv_obj_t* content = nullptr;
    lv_obj_t* graphContainer = nullptr;
    lv_obj_t* forceLabel = nullptr;
    lv_obj_t* displacementLabel = nullptr;
    lv_obj_t* timeLabel = nullptr;
    lv_obj_t* statusLabel = nullptr;
    lv_obj_t* startButton = nullptr;
    lv_obj_t* startButtonLabel = nullptr;
    lv_obj_t* rateDropdown = nullptr;
    lv_obj_t* emailInput = nullptr;
    lv_obj_t* emailErrorLabel = nullptr;

    lv_timer_t* refreshTimer = nullptr;
    lv_timer_t* viewTimer = nullptr;
};

} // namespace celulacarga
