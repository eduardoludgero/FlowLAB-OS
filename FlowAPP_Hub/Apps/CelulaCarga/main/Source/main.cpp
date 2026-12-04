// CelulaCarga: ponto de partida do app da célula de carga.
// A tela inicial mostra dois botões (modo aluno e modo professor); cada um abre a sua própria página.
// Os textos usam tr() com msgid em inglês e as traduções em translations/<locale>.po, como nos outros apps.

#include <AppLocalisation.h>

#include <app/event.h>
#include <app/scheduler.h>

#include <lvgl/lvgl.h>
#include <lvgl/widgets/toolbar.h>
#include <lvgl_window_manager/window_manager.h>

#include <tactility/check.h>

#include <cstdint>

namespace {

/** Must match manifest.properties' id */
constexpr auto* APP_ID = "flowlab.celulacarga";

struct Context {
    lv_obj_t* home = nullptr;
    lv_obj_t* mode = nullptr;
    lv_obj_t* modeTitle = nullptr;
};

/** Shows one page and hides the other. Requires the LVGL lock (we're inside a callback or create_widgets). */
void showPage(lv_obj_t* shown, lv_obj_t* hidden) {
    lv_obj_add_flag(hidden, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(shown, LV_OBJ_FLAG_HIDDEN);
}

/** A full-size page that takes the room left by the toolbar and centres its children. */
lv_obj_t* createPage(lv_obj_t* parent) {
    lv_obj_t* page = lv_obj_create(parent);
    lv_obj_remove_style_all(page);
    lv_obj_set_width(page, LV_PCT(100));
    lv_obj_set_flex_grow(page, 1);
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(page, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(page, 12, 0);
    lv_obj_remove_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    return page;
}

lv_obj_t* createButton(lv_obj_t* parent, const char* text, lv_event_cb_t callback, void* userData, int32_t width) {
    lv_obj_t* button = lv_button_create(parent);
    lv_obj_set_width(button, width);
    lv_obj_set_height(button, 56);
    lv_obj_t* label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, userData);
    return button;
}

void openMode(Context* ctx, const char* title) {
    lv_label_set_text(ctx->modeTitle, title);
    showPage(ctx->mode, ctx->home);
}

void onStudentClicked(lv_event_t* event) {
    openMode(static_cast<Context*>(lv_event_get_user_data(event)), tr("Student mode"));
}

void onTeacherClicked(lv_event_t* event) {
    openMode(static_cast<Context*>(lv_event_get_user_data(event)), tr("Teacher mode"));
}

void onBackClicked(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    showPage(ctx->home, ctx->mode);
}

void createWidgets(lv_obj_t* parent, void* userData) {
    auto* ctx = static_cast<Context*>(userData);

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(parent, 4, 0);
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    lvgl_toolbar_create(parent, tr("Load Cell"));

    ctx->home = createPage(parent);
    lv_obj_t* subtitle = lv_label_create(ctx->home);
    lv_label_set_text(subtitle, tr("Choose the mode"));
    createButton(ctx->home, tr("Student mode"), onStudentClicked, ctx, LV_PCT(85));
    createButton(ctx->home, tr("Teacher mode"), onTeacherClicked, ctx, LV_PCT(85));

    ctx->mode = createPage(parent);
    lv_obj_add_flag(ctx->mode, LV_OBJ_FLAG_HIDDEN);
    ctx->modeTitle = lv_label_create(ctx->mode);
    lv_label_set_text(ctx->modeTitle, tr("Student mode"));
    lv_obj_t* placeholder = lv_label_create(ctx->mode);
    lv_label_set_text(placeholder, tr("Under construction"));
    createButton(ctx->mode, tr("Back"), onBackClicked, ctx, LV_PCT(60));
}

void destroyWidgets(void* userData) {
    auto* ctx = static_cast<Context*>(userData);
    ctx->home = nullptr;
    ctx->mode = nullptr;
    ctx->modeTitle = nullptr;
}

} // namespace

extern "C" {

int main(int argc, char* argv[]) {
    AppL10nScope l10n(APP_ID);

    AppInstanceId appInstanceId = app_scheduler_current_app_id();
    Context ctx{};

    struct TaskEventGroup eventGroup {};
    task_event_group_construct(&eventGroup);

    struct AppEventSubscription subscription {};
    check(app_event_subscribe(&subscription, &eventGroup) == ERROR_NONE);

    WindowId window = window_manager_create_ext(appInstanceId, createWidgets, destroyWidgets, &ctx);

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

    window_manager_remove(window);
    check(app_event_unsubscribe(&subscription) == ERROR_NONE);
    task_event_group_destruct(&eventGroup);

    return 0;
}

}
