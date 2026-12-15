#pragma once

#include "Types.h"
#include "Assets.h"
#include "Config.h"
#include "LoadCellStore.h"
#include "MotorControl.h"
#include "SpecimenMath.h"
#include "SensorAds1261.h"
#include "EmailSender.h"
#include "Plot.h"
#include "CsvWriter.h"

#include <app/scheduler.h>
#include <lvgl/lvgl.h>
#include <lvgl_window_manager/window_manager.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace celulacarga {

/** In-memory copy of one assay's saved configuration, loaded on the app task at startup. */
struct AssayConfigCacheEntry {
    AssayType assay = AssayType::Traction;
    ConfigValue values[MAX_CONFIG_FIELDS] {};
    float stopMethodValues[STOP_METHOD_COUNT] {};
};

constexpr uint8_t MAX_ASSAY_CONFIGS = 16;

/**
 * App state, owned by main() and passed as the window's user_data.
 *
 * The whole acquisition/plot/UI pipeline runs on the LVGL task (via a refresh timer);
 * only the CSV flash writes are deferred to the kernel's file_ops task. There is therefore
 * no shared state that needs locking.
 *
 * The button artwork is loaded once in main() (it reads files and rasterizes SVG, which must not
 * happen on the LVGL task) and stays alive until the window is destroyed.
 */
struct Context {
    AppInstanceId appInstanceId = 0;
    WindowId window = 0;
    char dataDirectory[192] = "";
    /** Cached on the app task; the settings screen must not read flash on the LVGL task. */
    bool emailSecretConfigured = false;

    /** Registered load cells and the selected one, loaded from flash on the app task. */
    LoadCellProfile cellProfiles[MAX_LOAD_CELL_PROFILES];
    uint8_t cellProfileCount = 0;
    uint8_t cellProfileSelected = 0;

    // ── Navigation ────────────────────────────────────────────────────────────
    View view = View::ModeSelection;
    AccessMode mode = AccessMode::Student;
    AssayType assay = AssayType::Traction;
    SettingsTab settingsTab = SettingsTab::Email;
    std::string email;

    // ── Buttons (one image button per file of assets/btns_essays and assets/btns_mode) ───────
    std::vector<ImageButton> essayButtons;
    /** Scaled copies shown only on the assay-selection screen. */
    std::vector<ImageButton> essaySelectionButtons;
    std::vector<ImageButton> modeButtons;
    std::vector<ImageButton> motorButtons;
    /** Toolbar title of the test screen: the label of the essay button that was pressed. */
    std::string selectedEssay;
    /** The artwork of the selected essay (shown again on the configuration screen). */
    const ImageButton* selectedEssayAsset = nullptr;

    // ── Acquisition ───────────────────────────────────────────────────────────
    size_t rateIndex = SensorAds1261::DEFAULT_RATE_INDEX;
    /** Safety limit for real tests; edited in minutes on the Load Cell tab. */
    float maxTestTimeSec = DEFAULT_MAX_TEST_TIME_SEC;
    bool running = false;
    /** True while the automated test motion owns the motor. */
    bool testMotorActive = false;
    float elapsedSec = 0.0f;
    float nextSampleTime = 0.0f;
    uint32_t lastTickMs = 0;
    uint32_t lastFlushMs = 0;
    uint32_t lastPlotMs = 0;
    Sample lastSample{};

    /** Rupture detector state (reset at the start of every run). */
    bool ruptureFilterReady = false;
    float ruptureFilteredForceN = 0.0f;
    float rupturePeakForceN = 0.0f;
    float ruptureCandidateStartSec = -1.0f;
    /** Geometry snapshot used by the teacher report for the current run. */
    SpecimenGeometry runGeometry;

    // ── Subsystems ────────────────────────────────────────────────────────────
    MotorController motor;
    SensorAds1261 sensor;
    EmailSender emailSender;
    Plot plot;
    CsvWriter csv;
    EmailStatus lastEmailStatus = EmailStatus::Idle;

    // ── Configuration (current assay; loaded from flash when the assay is chosen) ──
    ConfigValue configValues[MAX_CONFIG_FIELDS] = {};
    uint8_t configFieldCount = 0;
    /** Saved configurations preloaded on the app task, so opening an assay never reads flash. */
    AssayConfigCacheEntry assayConfigs[MAX_ASSAY_CONFIGS] = {};
    uint8_t assayConfigCount = 0;
    /** Last StopValue of each stop method, so switching methods preserves what the user typed. */
    float stopMethodValues[STOP_METHOD_COUNT] = { 5.0f, 5.0f, 5.0f, 25.0f };
    /** Live "Area: …" label on the configuration screen. */
    lv_obj_t* configAreaLabel = nullptr;
    /** Per-field label and block widgets, so shape-/method-dependent labels and visibility update. */
    lv_obj_t* configFieldLabels[MAX_CONFIG_FIELDS] = {};
    lv_obj_t* configFieldRows[MAX_CONFIG_FIELDS] = {};
    lv_obj_t* configUnitLabels[MAX_CONFIG_FIELDS] = {};
    lv_obj_t* configFieldTextareas[MAX_CONFIG_FIELDS] = {};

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
    /** Motor jog buttons on the test screen; disabled while a test is running. */
    lv_obj_t* testMotorUpButton = nullptr;
    lv_obj_t* testMotorDownButton = nullptr;
    lv_obj_t* rateDropdown = nullptr;
    lv_obj_t* emailInput = nullptr;
    lv_obj_t* emailErrorLabel = nullptr;
    lv_obj_t* secretInput = nullptr;
    lv_obj_t* secretStatusLabel = nullptr;
    lv_obj_t* settingsTabs = nullptr;
    lv_obj_t* settingsEmailPanel = nullptr;
    lv_obj_t* settingsCellPanel = nullptr;
    lv_obj_t* settingsMotorPanel = nullptr;
    lv_obj_t* motorStatusLabel = nullptr;
    lv_obj_t* motorFrequencyInput = nullptr;
    lv_obj_t* motorPulsesInput = nullptr;
    lv_obj_t* motorRpmLabel = nullptr;
    lv_obj_t* motorRevolutionsInput = nullptr;
    lv_obj_t* motorDirectionDropdown = nullptr;
    lv_obj_t* motorMeasuredInput = nullptr;
    lv_obj_t* motorCalibrationLabel = nullptr;
    lv_obj_t* motorMessageLabel = nullptr;
    lv_obj_t* cellDropdown = nullptr;
    lv_obj_t* cellCapacityInput = nullptr;
    lv_obj_t* cellSensitivityInput = nullptr;
    lv_obj_t* cellMaxTimeInput = nullptr;
    lv_obj_t* cellStatusLabel = nullptr;
    lv_obj_t* unavailableLabel = nullptr;

    lv_timer_t* refreshTimer = nullptr;
    lv_timer_t* viewTimer = nullptr;
};

} // namespace celulacarga
