#include "Ui.h"

#include <AppLocalisation.h>

#include <app/event.h>
#include <lvgl/fonts.h>
#include <lvgl/lvgl.h>
#include <lvgl/widgets/toolbar.h>

#include <cstdio>
#include <cstring>

namespace temptest {

namespace {

constexpr uint32_t UI_REFRESH_MS = 200;
constexpr const char* PLACEHOLDER = "---- °C";

void onClose(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    app_event_emit_close(ctx->appInstanceId);
}

void onRefresh(lv_timer_t* timer) {
    auto* ctx = static_cast<Context*>(lv_timer_get_user_data(timer));
    if (ctx == nullptr || ctx->textarea == nullptr) return;

    bool valid = false;
    float temperature = 0.0f;
    if (!ctx->getSnapshot(valid, temperature)) return;

    char text[32];
    if (valid) {
        // 18-bit conversions land on 0.0625 °C steps, so four decimals show the full value.
        std::snprintf(text, sizeof(text), "%.4f °C", temperature);
    } else {
        std::snprintf(text, sizeof(text), "%s", tr("NO SENSOR"));
    }

    const char* current = lv_textarea_get_text(ctx->textarea);
    if (current != nullptr && std::strcmp(current, text) == 0) return;
    lv_textarea_set_text(ctx->textarea, text);
}

} // namespace

void createWidgets(lv_obj_t* parent, void* userData) {
    auto* ctx = static_cast<Context*>(userData);
    lv_obj_set_scrollable(parent, false);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(parent, 0, LV_PART_MAIN);

    lv_obj_t* toolbar = lvgl_toolbar_create(parent, tr("TempTest"));
    lvgl_toolbar_set_nav_action(toolbar, LV_SYMBOL_CLOSE, onClose, ctx);

    lv_obj_t* content = lv_obj_create(parent);
    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_style_border_width(content, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(content, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_pad_all(content, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(content, false);

    lv_obj_t* textarea = lv_textarea_create(content);
    ctx->textarea = textarea;

    lv_textarea_set_one_line(textarea, true);
    lv_textarea_set_text(textarea, PLACEHOLDER);
    lv_obj_set_size(textarea, LV_PCT(60), LV_SIZE_CONTENT);
    lv_obj_align(textarea, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_text_align(textarea, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(textarea, lvgl_get_text_font(FONT_SIZE_LARGE), LV_PART_MAIN);
    lv_obj_set_style_pad_all(textarea, 16, LV_PART_MAIN);

    // A read-only display: no touch focus, no scrolling and no cursor.
    lv_obj_set_clickable(textarea, false);
    lv_obj_set_click_focusable(textarea, false);
    lv_obj_set_scrollable(textarea, false);

    ctx->timer = lv_timer_create(onRefresh, UI_REFRESH_MS, ctx);
}

void destroyWidgets(void* userData) {
    auto* ctx = static_cast<Context*>(userData);
    if (ctx->timer != nullptr) {
        lv_timer_delete(ctx->timer);
        ctx->timer = nullptr;
    }
    ctx->textarea = nullptr;
}

} // namespace temptest
