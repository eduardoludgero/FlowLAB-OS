// CelulaCarga: load-cell app with two modes (student / teacher).
// - Both modes ask for the student's e-mail; the CSV is e-mailed automatically at the end.
// - Teacher mode has full control of the test configuration.
// The test buttons are the .svg files of assets/btns_essays (one button per file, labelled with
// the file name); the mode buttons come from assets/btns_mode. The acquisition is simulated
// (ADS1261 SPI driver comes later); data is plotted with the lightweight `gfx` library (outside
// LVGL) and recorded to a ";"-separated CSV.

#include "AppContext.h"
#include "AssayConfigStore.h"
#include "Assets.h"
#include "Assays.h"
#include "Layout.h"
#include "LoadCellStore.h"
#include "Ui.h"

#include <AppLocalisation.h>

#include <app/event.h>
#include <app/paths.h>
#include <app/scheduler.h>
#include <lvgl/lvgl.h>
#include <lvgl_window_manager/window_manager.h>

#include <tactility/check.h>

#include <sys/stat.h>

extern "C" {

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    using namespace celulacarga;

    AppL10nScope l10n(APP_ID);

    Context ctx {};
    ctx.appInstanceId = app_scheduler_current_app_id();

    // User data directory (CSV files live here). The app task may touch flash.
    if (app_paths_get_user_data_directory(APP_ID, ctx.dataDirectory, sizeof(ctx.dataDirectory)) == ERROR_NONE) {
        mkdir(ctx.dataDirectory, 0755);
    } else {
        ctx.dataDirectory[0] = '\0';
    }

    // The button artwork is rasterized here, on the app task: reading the files and running the SVG
    // rasterizer on the LVGL task would stall the UI.
    lv_coord_t screenWidth = 800;
    if (lvgl_try_lock(1000)) {
        const lv_coord_t width = lv_display_get_horizontal_resolution(nullptr);
        if (width > 0) screenWidth = width;
        lvgl_unlock();
    }
    // Only Traction and Flexure are active. The other artworks stay in assets/btns_essays but do
    // not become buttons (and are never even read/rasterized).
    const auto isActiveEssay = [](const std::string& fileName) {
        const AssayType assay = assayTypeForName(fileName);
        return assay == AssayType::Traction || assay == AssayType::Flexure;
    };
    ctx.essayButtons = loadImageButtons("btns_essays", layout::essayRasterWidth(screenWidth),
                                        layout::ESSAY_ART_HEIGHT, isActiveEssay);
    // The assay-selection screen shows the same two artworks 1.5x larger; the full-size copies
    // stay loaded for the configuration screen.
    ctx.essaySelectionButtons = loadImageButtons("btns_essays", layout::essaySelectionRasterWidth(screenWidth),
                                                 layout::ESSAY_SELECTION_ART_HEIGHT, isActiveEssay, true);
    ctx.modeButtons = loadImageButtons("btns_mode", layout::MODE_ART_WIDTH, layout::MODE_ART_HEIGHT);
    ctx.motorButtons = loadImageButtons("btns_motor", layout::MOTOR_ART_WIDTH, layout::MOTOR_ART_HEIGHT);

    // Load the registered load cells on the app task, then make the selected one the conversion
    // profile before probing the ADS1261.
    loadCellProfiles(ctx.cellProfiles, ctx.cellProfileCount, ctx.cellProfileSelected);
    ctx.maxTestTimeSec = loadMaxTestTimeSec();
    if (ctx.cellProfileSelected < ctx.cellProfileCount) {
        const LoadCellProfile& profile = ctx.cellProfiles[ctx.cellProfileSelected];
        ctx.sensor.setLoadCell(profile.capacityKg, profile.sensitivityMvPerV);
    }

    // Preload the saved assay configurations on the app task. Opening an assay from the LVGL task
    // must not touch Preferences/flash (the firmware logs an error for file access there).
    const AssayType activeAssays[] = { AssayType::Traction, AssayType::Flexure };
    for (const AssayType assay : activeAssays) {
        if (ctx.assayConfigCount >= MAX_ASSAY_CONFIGS) break;
        AssayConfigCacheEntry& entry = ctx.assayConfigs[ctx.assayConfigCount++];
        entry.assay = assay;
        const ConfigSchema schema = configSchemaFor(assay);
        configDefaultsFor(assay, entry.values);
        for (uint8_t i = 0; i < STOP_METHOD_COUNT; i++) {
            entry.stopMethodValues[i] = stopMethodDefaultValue(static_cast<StopMethod>(i));
        }
        loadAssayConfig(assay, schema, entry.values, entry.stopMethodValues);
    }

    // Probe the ADS1261 once on the app task (not on the LVGL task) so the log shows whether
    // the flat cable/SPI link is alive as soon as the app opens. If it fails, the sensor
    // falls back to the simulated curve.
    ctx.sensor.begin(SensorAds1261::RATES[ctx.rateIndex], RUN_DURATION_SEC);
    ctx.motor.begin();
    ctx.emailSecretConfigured = EmailSender::hasSecret();

    struct TaskEventGroup eventGroup {};
    task_event_group_construct(&eventGroup);
    struct AppEventSubscription subscription {};
    check(app_event_subscribe(&subscription, &eventGroup) == ERROR_NONE);

    ctx.window = window_manager_create_ext(ctx.appInstanceId, uiCreateWidgets, uiDestroyWidgets, &ctx);

    bool shouldClose = false;
    while (!shouldClose) {
        task_event_group_wait_any(&eventGroup, nullptr, portMAX_DELAY);

        struct AppEvent event;
        while (app_event_poll(&subscription, &event) == ERROR_NONE) {
            if (event.type == APP_EVENT_CLOSE) {
                shouldClose = true;
                break;
            }
        }
    }

    window_manager_remove(ctx.window);
    ctx.motor.end();
    ctx.emailSender.stop();
    ctx.sensor.end();
    check(app_event_unsubscribe(&subscription) == ERROR_NONE);
    task_event_group_destruct(&eventGroup);

    // uiDestroyWidgets() already released the artwork; this is a no-op if it ran.
    freeImageButtons(ctx.essayButtons);
    freeImageButtons(ctx.essaySelectionButtons);
    freeImageButtons(ctx.modeButtons);
    freeImageButtons(ctx.motorButtons);

    return 0;
}

}
