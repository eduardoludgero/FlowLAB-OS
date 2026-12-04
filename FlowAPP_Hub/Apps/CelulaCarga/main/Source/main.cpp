// CelulaCarga: load-cell app with two modes (student / teacher).
// - Student mode: asks for an e-mail, then runs a traction/compression test.
// - Teacher mode: full control, no e-mail.
// The acquisition is simulated (ADS1261 SPI driver comes later); data is plotted with the
// lightweight `gfx` library (outside LVGL) and recorded to a ";"-separated CSV.

#include "AppContext.h"
#include "Ui.h"

#include <AppLocalisation.h>

#include <app/event.h>
#include <app/paths.h>
#include <app/scheduler.h>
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
    check(app_event_unsubscribe(&subscription) == ERROR_NONE);
    task_event_group_destruct(&eventGroup);

    return 0;
}

}
