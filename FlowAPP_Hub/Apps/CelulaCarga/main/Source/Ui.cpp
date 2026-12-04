#include "Ui.h"

#include "AppContext.h"

#include <AppLocalisation.h>

#include <lvgl/lvgl.h>
#include <lvgl/widgets/toolbar.h>

#include <cstdio>
#include <string>

namespace celulacarga {

namespace {

constexpr uint32_t REFRESH_PERIOD_MS = 33; // ~30 FPS

// ── Helpers ───────────────────────────────────────────────────────────────────

lv_obj_t* makeButton(lv_obj_t* parent, const char* text, lv_event_cb_t callback, void* userData, lv_coord_t width) {
    lv_obj_t* button = lv_button_create(parent);
    if (width > 0) lv_obj_set_width(button, width);
    lv_obj_t* label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, userData);
    return button;
}

lv_obj_t* makeRow(lv_obj_t* parent) {
    lv_obj_t* row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    return row;
}

std::string trim(const std::string& text) {
    const size_t begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return "";
    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

// Forward declarations (defined in the "Views" section below).
void showView(Context* ctx, View view);
void buildView(Context* ctx);

// ── Run control ───────────────────────────────────────────────────────────────

void updateValueLabels(Context* ctx) {
    char buf[64];
    if (ctx->forceLabel) {
        snprintf(buf, sizeof(buf), "%s: %.1f N", tr("Force"), static_cast<double>(ctx->lastSample.forceN));
        lv_label_set_text(ctx->forceLabel, buf);
    }
    if (ctx->displacementLabel) {
        snprintf(buf, sizeof(buf), "%s: %.2f mm", tr("Displacement"), static_cast<double>(ctx->lastSample.displacementMm));
        lv_label_set_text(ctx->displacementLabel, buf);
    }
    if (ctx->timeLabel) {
        snprintf(buf, sizeof(buf), "%s: %.1f s", tr("Time"), static_cast<double>(ctx->elapsedSec));
        lv_label_set_text(ctx->timeLabel, buf);
    }
}

void updateStartButton(Context* ctx) {
    if (ctx->startButtonLabel) {
        lv_label_set_text(ctx->startButtonLabel, ctx->running ? tr("Stop test") : tr("Start test..."));
    }
}

void startRun(Context* ctx) {
    ctx->elapsedSec = 0.0f;
    ctx->nextSampleTime = 0.0f;
    ctx->lastTickMs = 0;
    ctx->lastFlushMs = lv_tick_get();
    ctx->lastSample = Sample{};

    ctx->sensor.begin(SensorAds1261::RATES[ctx->rateIndex]);
    ctx->plot.beginData(plotRangeFor(ctx->assay));

    const std::string subject = (ctx->mode == AccessMode::Student) ? ctx->email : "professor";
    ctx->csv.start(ctx->dataDirectory, subject);

    ctx->running = true;
    updateStartButton(ctx);
    if (ctx->statusLabel) lv_label_set_text(ctx->statusLabel, tr("Recording"));
}

void stopRun(Context* ctx) {
    ctx->running = false;
    ctx->csv.stop();
    updateStartButton(ctx);
    if (ctx->statusLabel) lv_label_set_text(ctx->statusLabel, tr("Ready"));
}

// ── Callbacks ─────────────────────────────────────────────────────────────────

void onRefresh(lv_timer_t* timer) {
    auto* ctx = static_cast<Context*>(lv_timer_get_user_data(timer));
    if (ctx->root == nullptr) return;
    if (window_manager_get_state(ctx->window) != WINDOW_STATE_GRANTED) return;
    if (!ctx->running) return;

    const uint32_t now = lv_tick_get();
    float dt = (ctx->lastTickMs == 0) ? (1.0f / 30.0f) : static_cast<float>(now - ctx->lastTickMs) / 1000.0f;
    if (dt > 0.2f) dt = 0.2f; // long stall (app buried): don't lurch
    ctx->lastTickMs = now;

    // Generate the samples elapsed since the last tick, at the selected rate.
    int generated = 0;
    while (ctx->nextSampleTime <= ctx->elapsedSec + dt && generated++ < 5000) {
        const Sample sample = ctx->sensor.next(ctx->nextSampleTime, ctx->assay);
        ctx->csv.write(sample.timeSec, sample.forceN, sample.displacementMm);
        ctx->plot.addSample(sample);
        ctx->lastSample = sample;
        ctx->nextSampleTime += ctx->sensor.sampleIntervalSec();
    }
    ctx->elapsedSec += dt;

    if (now - ctx->lastFlushMs >= 1000) {
        ctx->csv.flush();
        ctx->lastFlushMs = now;
    }

    updateValueLabels(ctx);
    ctx->plot.render();
}

void onViewTimer(lv_timer_t* timer) {
    auto* ctx = static_cast<Context*>(lv_timer_get_user_data(timer));
    ctx->viewTimer = nullptr;
    buildView(ctx);
}

void onBack(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    switch (ctx->view) {
        case View::Email:
            showView(ctx, View::ModeSelection);
            break;
        case View::AssaySelection:
            showView(ctx, (ctx->mode == AccessMode::Student) ? View::Email : View::ModeSelection);
            break;
        case View::Test:
            showView(ctx, View::AssaySelection);
            break;
        default:
            break;
    }
}

void onStudent(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->mode = AccessMode::Student;
    showView(ctx, View::Email);
}

void onTeacher(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->mode = AccessMode::Teacher;
    ctx->email.clear();
    showView(ctx, View::AssaySelection);
}

void onEmailContinue(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    const std::string email = trim(ctx->emailInput ? lv_textarea_get_text(ctx->emailInput) : "");
    if (email.empty()) {
        if (ctx->emailErrorLabel) {
            lv_label_set_text(ctx->emailErrorLabel, tr("Email is required"));
            lv_obj_remove_flag(ctx->emailErrorLabel, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    ctx->email = email;
    showView(ctx, View::AssaySelection);
}

void onAssayTraction(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->assay = AssayType::Traction;
    showView(ctx, View::Test);
}

void onAssayCompression(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->assay = AssayType::Compression;
    showView(ctx, View::Test);
}

void onStartStop(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    if (ctx->running) {
        stopRun(ctx);
    } else {
        startRun(ctx);
    }
}

void onRateChanged(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    if (ctx->rateDropdown == nullptr) return;
    const uint32_t index = lv_dropdown_get_selected(ctx->rateDropdown);
    if (index < SensorAds1261::RATE_COUNT) {
        ctx->rateIndex = index;
        ctx->sensor.begin(SensorAds1261::RATES[ctx->rateIndex]);
    }
}

void onGraphSizeChanged(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    if (ctx->graphContainer == nullptr) return;
    const lv_coord_t width = lv_obj_get_content_width(ctx->graphContainer);
    const lv_coord_t height = lv_obj_get_content_height(ctx->graphContainer);
    ctx->plot.resize(width, height);
    ctx->plot.render();
}

// ── Views ─────────────────────────────────────────────────────────────────────

void showView(Context* ctx, View view) {
    ctx->view = view;
    if (ctx->viewTimer == nullptr) {
        ctx->viewTimer = lv_timer_create(onViewTimer, 0, ctx);
        lv_timer_set_repeat_count(ctx->viewTimer, 1);
    }
}

void buildModeSelection(Context* ctx) {
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t* subtitle = lv_label_create(ctx->content);
    lv_label_set_text(subtitle, tr("Choose the mode"));
    makeButton(ctx->content, tr("Student mode"), onStudent, ctx, LV_PCT(85));
    makeButton(ctx->content, tr("Teacher mode"), onTeacher, ctx, LV_PCT(85));
}

void buildEmail(Context* ctx) {
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* title = lv_label_create(ctx->content);
    lv_label_set_text(title, tr("Student email"));

    ctx->emailInput = lv_textarea_create(ctx->content);
    lv_obj_set_width(ctx->emailInput, LV_PCT(85));
    lv_textarea_set_one_line(ctx->emailInput, true);
    lv_textarea_set_placeholder_text(ctx->emailInput, tr("name@example.com"));
    lv_textarea_set_max_length(ctx->emailInput, 64);

    ctx->emailErrorLabel = lv_label_create(ctx->content);
    lv_label_set_text(ctx->emailErrorLabel, tr("Email is required"));
    lv_obj_add_flag(ctx->emailErrorLabel, LV_OBJ_FLAG_HIDDEN);

    makeButton(ctx->content, tr("Continue"), onEmailContinue, ctx, LV_PCT(60));
}

void buildAssaySelection(Context* ctx) {
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* subtitle = lv_label_create(ctx->content);
    lv_label_set_text(subtitle, tr("Choose the test"));
    makeButton(ctx->content, tr("Traction test"), onAssayTraction, ctx, LV_PCT(85));
    makeButton(ctx->content, tr("Compression test"), onAssayCompression, ctx, LV_PCT(85));
}

void buildTest(Context* ctx) {
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    // Rate row.
    lv_obj_t* rateRow = makeRow(ctx->content);
    lv_obj_set_style_pad_column(rateRow, 8, 0);
    lv_obj_t* rateLabel = lv_label_create(rateRow);
    lv_label_set_text(rateLabel, tr("Acquisition rate"));
    ctx->rateDropdown = lv_dropdown_create(rateRow);
    lv_dropdown_set_options(ctx->rateDropdown, SensorAds1261::rateOptions());
    lv_dropdown_set_selected(ctx->rateDropdown, static_cast<uint32_t>(ctx->rateIndex));
    lv_obj_set_width(ctx->rateDropdown, 120);
    lv_obj_add_event_cb(ctx->rateDropdown, onRateChanged, LV_EVENT_VALUE_CHANGED, ctx);

    // Value row.
    lv_obj_t* valueRow = makeRow(ctx->content);
    lv_obj_set_flex_align(valueRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ctx->forceLabel = lv_label_create(valueRow);
    ctx->displacementLabel = lv_label_create(valueRow);
    ctx->timeLabel = lv_label_create(valueRow);
    updateValueLabels(ctx);

    // Graph area.
    ctx->graphContainer = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(ctx->graphContainer);
    lv_obj_set_width(ctx->graphContainer, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->graphContainer, 1);
    lv_obj_remove_flag(ctx->graphContainer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(ctx->graphContainer, onGraphSizeChanged, LV_EVENT_SIZE_CHANGED, ctx);
    ctx->plot.attach(ctx->graphContainer,
                     lv_obj_get_content_width(ctx->graphContainer),
                     lv_obj_get_content_height(ctx->graphContainer));
    ctx->plot.beginData(plotRangeFor(ctx->assay));

    // Bottom row: status on the left, the start button on the right.
    lv_obj_t* bottomRow = makeRow(ctx->content);
    lv_obj_set_flex_align(bottomRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bottomRow, 8, 0);

    ctx->statusLabel = lv_label_create(bottomRow);
    lv_label_set_text(ctx->statusLabel, tr("Ready"));

    ctx->startButton = lv_button_create(bottomRow);
    ctx->startButtonLabel = lv_label_create(ctx->startButton);
    lv_obj_center(ctx->startButtonLabel);
    lv_obj_add_event_cb(ctx->startButton, onStartStop, LV_EVENT_CLICKED, ctx);
    updateStartButton(ctx);

    ctx->plot.render();
}

void buildView(Context* ctx) {
    if (ctx->root == nullptr) return;

    ctx->plot.detach();
    lv_obj_clean(ctx->root);

    ctx->toolbar = nullptr;
    ctx->content = nullptr;
    ctx->graphContainer = nullptr;
    ctx->forceLabel = nullptr;
    ctx->displacementLabel = nullptr;
    ctx->timeLabel = nullptr;
    ctx->statusLabel = nullptr;
    ctx->startButton = nullptr;
    ctx->startButtonLabel = nullptr;
    ctx->rateDropdown = nullptr;
    ctx->emailInput = nullptr;
    ctx->emailErrorLabel = nullptr;

    // Toolbar: title and navigation action depend on the current view.
    switch (ctx->view) {
        case View::ModeSelection:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Load Cell"));
            break;
        case View::Email:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Student mode"));
            lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBack, ctx);
            break;
        case View::AssaySelection:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Choose the test"));
            lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBack, ctx);
            break;
        case View::Test:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, ctx->assay == AssayType::Traction ? tr("Traction") : tr("Compression"));
            lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBack, ctx);
            break;
    }

    ctx->content = lv_obj_create(ctx->root);
    lv_obj_remove_style_all(ctx->content);
    lv_obj_set_width(ctx->content, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->content, 1);
    lv_obj_set_flex_flow(ctx->content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(ctx->content, 4, 0);
    lv_obj_remove_flag(ctx->content, LV_OBJ_FLAG_SCROLLABLE);

    switch (ctx->view) {
        case View::ModeSelection: buildModeSelection(ctx); break;
        case View::Email: buildEmail(ctx); break;
        case View::AssaySelection: buildAssaySelection(ctx); break;
        case View::Test: buildTest(ctx); break;
    }
}

} // namespace

void uiCreateWidgets(lv_obj_t* parent, void* userData) {
    auto* ctx = static_cast<Context*>(userData);
    ctx->root = parent;
    ctx->view = View::ModeSelection;

    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(parent, 4, 0);

    buildView(ctx);

    if (ctx->refreshTimer == nullptr) {
        ctx->refreshTimer = lv_timer_create(onRefresh, REFRESH_PERIOD_MS, ctx);
    }
}

void uiDestroyWidgets(void* userData) {
    auto* ctx = static_cast<Context*>(userData);
    if (ctx->running) {
        ctx->running = false;
        ctx->csv.stop();
    }
    if (ctx->refreshTimer) {
        lv_timer_delete(ctx->refreshTimer);
        ctx->refreshTimer = nullptr;
    }
    if (ctx->viewTimer) {
        lv_timer_delete(ctx->viewTimer);
        ctx->viewTimer = nullptr;
    }
    ctx->plot.detach();
    ctx->root = nullptr;
    ctx->toolbar = nullptr;
    ctx->content = nullptr;
    ctx->graphContainer = nullptr;
    ctx->forceLabel = nullptr;
    ctx->displacementLabel = nullptr;
    ctx->timeLabel = nullptr;
    ctx->statusLabel = nullptr;
    ctx->startButton = nullptr;
    ctx->startButtonLabel = nullptr;
    ctx->rateDropdown = nullptr;
    ctx->emailInput = nullptr;
    ctx->emailErrorLabel = nullptr;
}

} // namespace celulacarga
