#include "Ui.h"

#include "AppContext.h"
#include "AssayConfigStore.h"
#include "Assays.h"
#include "Config.h"
#include "Layout.h"
#include "SpecimenMath.h"
#include "TeacherReport.h"

#include <AppLocalisation.h>

#include <lvgl/devices/keyboard.h>
#include <lvgl/fonts.h>
#include <lvgl/lvgl.h>
#include <lvgl/theme.h>
#include <lvgl/widgets/tabs.h>
#include <lvgl/widgets/toolbar.h>
#include <tactility/log.h>

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace celulacarga {

namespace {

/** Tag of the app's log lines (`idf.py monitor` / WebServer logs). */
constexpr auto* TAG = "CelulaCarga";

constexpr uint32_t REFRESH_PERIOD_MS = 42; // ~24 FPS
/** Plot on every refresh: 24 FPS with ~2.5 points per frame at 60 points/s. */
constexpr uint32_t PLOT_PERIOD_MS = 40;

using layout::ESSAY_ART_HEIGHT;
using layout::ESSAY_SELECTION_ART_HEIGHT;
using layout::LABEL_HEIGHT;
using layout::MODE_GAP;
using layout::MODE_ART_HEIGHT;
using layout::MODE_ART_WIDTH;
using layout::MOTOR_ART_HEIGHT;
using layout::MOTOR_ART_WIDTH;
using layout::SCREEN_MARGIN;
using layout::TILE_GAP;
using layout::TILE_PAD;

// ── Helpers ───────────────────────────────────────────────────────────────────

lv_obj_t* makeButton(lv_obj_t* parent, const char* text, lv_event_cb_t callback, void* userData, lv_coord_t width) {
    lv_obj_t* button = lv_button_create(parent);
    if (width > 0) lv_obj_set_width(button, width);
    lv_obj_t* label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    if (callback != nullptr) {
        lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, userData);
    }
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

/**
 * The asset file name without its extension, in lower case and with "-"/"_" turned into single
 * spaces: "Ensaio-de-Tracao.svg" and "ensaio_de_tracao.SVG" both become "ensaio de tracao".
 */
std::string normalizedStem(const std::string& fileName) {
    std::string stem = fileName;
    const size_t dot = stem.find_last_of('.');
    if (dot != std::string::npos) stem.resize(dot);

    std::string normalized;
    bool pendingSpace = false;
    for (const char c : stem) {
        if (c == '-' || c == '_' || c == ' ') {
            pendingSpace = !normalized.empty();
            continue;
        }
        if (pendingSpace) {
            normalized += ' ';
            pendingSpace = false;
        }
        normalized += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return normalized;
}

bool matchesAnyStem(const std::string& fileName, const char* const* stems, size_t count) {
    const std::string stem = normalizedStem(fileName);
    for (size_t i = 0; i < count; i++) {
        if (stem == stems[i]) return true;
    }
    return false;
}

bool isStudentAsset(const std::string& fileName) {
    static const char* const STEMS[] = { "modo aluno", "aluno", "student", "modo student" };
    return matchesAnyStem(fileName, STEMS, sizeof(STEMS) / sizeof(STEMS[0]));
}

/** True when the dark theme is active (the tile captions are drawn white there). */
bool themeIsDark() {
    LvglThemeSettings settings {};
    lvgl_theme_get_settings(&settings);
    return settings.is_dark;
}

/** Translates each '\n'-separated option of a Choice field (each option is an English msgid). */
std::string translatedOptions(const char* options) {
    std::string result;
    std::string remaining(options);
    while (!remaining.empty()) {
        const size_t pos = remaining.find('\n');
        const std::string part = (pos == std::string::npos) ? remaining : remaining.substr(0, pos);
        result += tr(part.c_str());
        if (pos == std::string::npos) break;
        result += '\n';
        remaining.erase(0, pos + 1);
    }
    return result;
}

/**
 * An image button: the artwork inside a fixed box, and the label that the asset file name carries
 * below it. The button's user data is the ImageButton itself, so a single click callback can tell
 * which asset was pressed.
 *
 * Every object inside the button is made transparent to clicks: LVGL makes every object clickable
 * by default, so a full-size container would swallow the click and the button would never hear it.
 */
lv_obj_t* makeImageTile(lv_obj_t* parent, const ImageButton& asset, const char* labelText,
                        lv_coord_t artWidth, lv_coord_t artHeight, lv_event_cb_t callback, void* userData,
                        bool alignBottom = false) {
    const lv_coord_t tileWidth = artWidth + 2 * TILE_PAD;
    const lv_coord_t tileHeight = artHeight + LABEL_HEIGHT + 2 * TILE_PAD + 4;

    lv_obj_t* tile = lv_button_create(parent);
    lv_obj_set_size(tile, tileWidth, tileHeight);
    lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_radius(tile, 14, 0);
    lv_obj_set_style_pad_all(tile, TILE_PAD, 0);
    lv_obj_set_style_pad_row(tile, 4, 0);
    // The theme reserves a margin around every button for its focus outline. Inside the grid that
    // margin eats 8 px per tile and makes the row wrap one button early, so drop it here.
    lv_obj_set_style_margin_all(tile, 0, 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(tile, 0, 0);
    lv_obj_set_style_border_width(tile, 0, 0);
    // A soft highlight is the only chrome the tile gets, so the artwork floats on the screen.
    lv_obj_set_style_bg_color(tile, lv_obj_get_style_text_color(parent, LV_PART_MAIN), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(tile, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* art = lv_obj_create(tile);
    lv_obj_remove_style_all(art);
    lv_obj_set_size(art, artWidth, artHeight);
    lv_obj_remove_flag(art, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(art, LV_OBJ_FLAG_SCROLLABLE);
    // Never clip the artwork: if the decoded image turns out bigger than the box, it overflows
    // (visible, and reported in the log) instead of being cut in the middle.
    lv_obj_add_flag(art, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_flex_flow(art, LV_FLEX_FLOW_ROW);
    // Bottom aligned when the artworks have different heights (the mode avatars): they then stand on
    // the same baseline instead of floating at different heights.
    lv_obj_set_flex_align(art, LV_FLEX_ALIGN_CENTER,
                          alignBottom ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    if (asset.image.data != nullptr && asset.image.header.w > 0 && asset.image.header.h > 0) {
        lv_obj_t* image = lv_image_create(art);
        lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE);
        lv_image_set_src(image, &asset.image);

        // LVGL sizes the widget from the source it actually decoded, which for a PNG may differ from
        // the header we read from the file. The box must fit what is drawn: if the decoded image is
        // bigger, grow the box (and the tile) instead of clipping the drawing.
        const lv_coord_t decodedWidth = lv_obj_get_width(image);
        const lv_coord_t decodedHeight = lv_obj_get_height(image);
        if (decodedWidth > artWidth) artWidth = decodedWidth;
        if (decodedHeight > artHeight) artHeight = decodedHeight;
        lv_obj_set_size(art, artWidth, artHeight);
        lv_obj_set_size(tile, artWidth + 2 * TILE_PAD, artHeight + LABEL_HEIGHT + 2 * TILE_PAD + 4);
        lv_obj_set_size(image, artWidth, artHeight);
    } else {
        lv_obj_t* placeholder = lv_label_create(art);
        lv_obj_remove_flag(placeholder, LV_OBJ_FLAG_CLICKABLE);
        lv_label_set_text(placeholder, LV_SYMBOL_IMAGE);
    }

    lv_obj_t* label = lv_label_create(tile);
    lv_obj_remove_flag(label, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_height(label, LABEL_HEIGHT);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    // Same font and size as the "Choose the mode" subtitle. The caption uses a fixed colour that
    // matches the appearance: white in the dark theme, black in the light theme. The theme's own
    // label colour is the accent (blue in dark, white in light), which is not what these captions
    // should use over the artwork.
    lv_obj_set_style_text_font(label, lvgl_get_text_font(FONT_SIZE_DEFAULT), 0);
    lv_obj_set_style_text_color(label, themeIsDark() ? lv_color_hex(0xFFFFFF) : lv_color_hex(0x000000), 0);
    lv_label_set_text(label, labelText);

    lv_obj_set_user_data(tile, const_cast<ImageButton*>(&asset));
    if (callback != nullptr) {
        lv_obj_add_event_cb(tile, callback, LV_EVENT_CLICKED, userData);
    }
    return tile;
}

/** Finds a loaded image button by its asset file name. */
const ImageButton* findImageButton(const std::vector<ImageButton>& buttons, const char* fileName) {
    for (const ImageButton& button : buttons) {
        if (button.fileName == fileName) return &button;
    }
    return nullptr;
}

/** The ImageButton behind a click on one of the image tiles. */
const ImageButton* clickedAsset(lv_event_t* event) {
    auto* asset = static_cast<const ImageButton*>(lv_obj_get_user_data(lv_event_get_current_target_obj(event)));
    if (asset == nullptr) {
        LOG_W(TAG, "A tile was clicked but carries no asset");
    }
    return asset;
}

// Forward declarations (defined in the "Views" section below).
void showView(Context* ctx, View view);
void buildView(Context* ctx);
void syncConfigNumberWidget(Context* ctx, uint8_t fieldIndex);

/** Opens the test view for an assay and resets its configuration to the defaults. */
void openTest(Context* ctx, AssayType assay) {
    ctx->assay = assay;
    const ConfigSchema schema = configSchemaFor(assay);
    ctx->configFieldCount = schema.count;

    bool loadedFromCache = false;
    for (uint8_t i = 0; i < ctx->assayConfigCount; i++) {
        const AssayConfigCacheEntry& entry = ctx->assayConfigs[i];
        if (entry.assay != assay) continue;
        for (uint8_t f = 0; f < schema.count; f++) {
            ctx->configValues[f] = entry.values[f];
        }
        for (uint8_t m = 0; m < STOP_METHOD_COUNT; m++) {
            ctx->stopMethodValues[m] = entry.stopMethodValues[m];
        }
        loadedFromCache = true;
        break;
    }
    if (!loadedFromCache) {
        configDefaultsFor(assay, ctx->configValues);
        for (uint8_t i = 0; i < STOP_METHOD_COUNT; i++) {
            ctx->stopMethodValues[i] = stopMethodDefaultValue(static_cast<StopMethod>(i));
        }
    }

    const int stopValueIdx = configFieldIndex(schema, ConfigFieldId::StopValue);
    if (stopValueIdx >= 0) {
        const StopMethod method = stopMethodFromIndex(configChoice(schema, ctx->configValues, ConfigFieldId::StopMode));
        const uint8_t methodIndex = static_cast<uint8_t>(method);
        if (methodIndex < STOP_METHOD_COUNT) {
            // Keep the visible stop value and the per-method cache in sync even if an older or
            // partially written settings file was loaded.
            ctx->stopMethodValues[methodIndex] = ctx->configValues[stopValueIdx].number;
        }
    }
    showView(ctx, View::Test);
}

/** Mirrors the current configuration into the in-memory cache used when the assay is reopened. */
void storeAssayConfigCache(Context* ctx) {
    const ConfigSchema schema = configSchemaFor(ctx->assay);
    for (uint8_t i = 0; i < ctx->assayConfigCount; i++) {
        AssayConfigCacheEntry& entry = ctx->assayConfigs[i];
        if (entry.assay != ctx->assay) continue;
        for (uint8_t f = 0; f < schema.count; f++) {
            entry.values[f] = ctx->configValues[f];
        }
        for (uint8_t m = 0; m < STOP_METHOD_COUNT; m++) {
            entry.stopMethodValues[m] = ctx->stopMethodValues[m];
        }
        return;
    }
}

/** Refreshes the live area label of the configuration screen. */
void updateConfigArea(Context* ctx) {
    if (ctx->configAreaLabel == nullptr) return;
    const ConfigSchema schema = configSchemaFor(ctx->assay);
    const float area = specimenArea(schema, ctx->configValues);
    char buf[64];
    snprintf(buf, sizeof(buf), "%s: %.1f mm²", tr("Area"), static_cast<double>(area));
    lv_label_set_text(ctx->configAreaLabel, buf);
}

/** Adjusts the stop-value label/unit and shows the extra rupture fields only for that method. */
void updateStopFields(Context* ctx) {
    const ConfigSchema schema = configSchemaFor(ctx->assay);
    const StopMethod method = stopMethodFromIndex(configChoice(schema, ctx->configValues, ConfigFieldId::StopMode));

    const int stopValueIdx = configFieldIndex(schema, ConfigFieldId::StopValue);
    if (stopValueIdx >= 0) {
        const char* label = tr("Criterion value");
        const char* unit = "";
        switch (method) {
            case StopMethod::Time: label = tr("Time"); unit = "s"; break;
            case StopMethod::Force: label = tr("Force"); unit = "N"; break;
            case StopMethod::Displacement: label = tr("Displacement"); unit = "mm"; break;
            case StopMethod::Rupture: label = tr("Drop from peak"); unit = "%"; break;
        }
        if (ctx->configFieldLabels[stopValueIdx] != nullptr) {
            lv_label_set_text(ctx->configFieldLabels[stopValueIdx], label);
        }
        if (ctx->configUnitLabels[stopValueIdx] != nullptr) {
            lv_label_set_text(ctx->configUnitLabels[stopValueIdx], unit);
        }
    }

    const bool showRupture = (method == StopMethod::Rupture);
    const int confirmIdx = configFieldIndex(schema, ConfigFieldId::RuptureConfirm);
    if (confirmIdx >= 0 && ctx->configFieldRows[confirmIdx] != nullptr) {
        if (showRupture) {
            lv_obj_remove_flag(ctx->configFieldRows[confirmIdx], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(ctx->configFieldRows[confirmIdx], LV_OBJ_FLAG_HIDDEN);
        }
    }
    const int minForceIdx = configFieldIndex(schema, ConfigFieldId::RuptureMinForce);
    if (minForceIdx >= 0 && ctx->configFieldRows[minForceIdx] != nullptr) {
        if (showRupture) {
            lv_obj_remove_flag(ctx->configFieldRows[minForceIdx], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(ctx->configFieldRows[minForceIdx], LV_OBJ_FLAG_HIDDEN);
        }
    }
}

/** Adjusts the dimension labels and visibility to the selected specimen shape. */
void updateDimFields(Context* ctx) {
    const ConfigSchema schema = configSchemaFor(ctx->assay);
    const int shapeIdx = configFieldIndex(schema, ConfigFieldId::Shape);
    const int dimAIdx = configFieldIndex(schema, ConfigFieldId::DimA);
    const int dimBIdx = configFieldIndex(schema, ConfigFieldId::DimB);
    const uint8_t shape = (shapeIdx >= 0) ? ctx->configValues[shapeIdx].index : 0;

    if (dimAIdx >= 0 && ctx->configFieldLabels[dimAIdx] != nullptr) {
        const char* text = (shape == 0) ? tr("Diameter") : (shape == 1) ? tr("Side") : tr("Width");
        lv_label_set_text(ctx->configFieldLabels[dimAIdx], text);
    }
    if (dimBIdx >= 0 && ctx->configFieldRows[dimBIdx] != nullptr) {
        if (shape == 2) {
            lv_obj_remove_flag(ctx->configFieldRows[dimBIdx], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(ctx->configFieldRows[dimBIdx], LV_OBJ_FLAG_HIDDEN);
        }
    }

    // Gauge length feeds the teacher report's traction strain equation only.
    const int gaugeIdx = configFieldIndex(schema, ConfigFieldId::GaugeLength);
    if (gaugeIdx >= 0 && ctx->configFieldRows[gaugeIdx] != nullptr) {
        if (ctx->mode == AccessMode::Teacher) {
            lv_obj_remove_flag(ctx->configFieldRows[gaugeIdx], LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(ctx->configFieldRows[gaugeIdx], LV_OBJ_FLAG_HIDDEN);
        }
    }

    updateStopFields(ctx);
}

// ── Run control ───────────────────────────────────────────────────────────────

void updateValueLabels(Context* ctx) {
    char buf[64];
    if (ctx->forceLabel) {
        if (ctx->sensor.isReal()) {
            snprintf(buf, sizeof(buf), "%s: %.1f N  ADC %ld", tr("Force"),
                static_cast<double>(ctx->lastSample.forceN), static_cast<long>(ctx->sensor.lastRaw()));
        } else {
            snprintf(buf, sizeof(buf), "%s: %.1f N", tr("Force"), static_cast<double>(ctx->lastSample.forceN));
        }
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

    lv_obj_t* jogButtons[] = { ctx->testMotorUpButton, ctx->testMotorDownButton };
    for (lv_obj_t* button : jogButtons) {
        if (button == nullptr) continue;
        if (ctx->running) {
            lv_obj_add_state(button, LV_STATE_DISABLED);
        } else {
            lv_obj_remove_state(button, LV_STATE_DISABLED);
        }
    }
}

/**
 * Feeds one sample to the rupture detector. A rupture is a sustained drop of the force relative
 * to the highest force seen so far; the force is filtered lightly so transducer noise doesn't
 * start the candidate window. Returns true when the drop has lasted for the configured time.
 */
bool updateRuptureDetection(Context* ctx, const Sample& sample) {
    const ConfigSchema schema = configSchemaFor(ctx->assay);
    const float dropPercent = configNumber(schema, ctx->configValues, ConfigFieldId::StopValue);
    const float confirmMs = configNumber(schema, ctx->configValues, ConfigFieldId::RuptureConfirm);
    const float minPeak = configNumber(schema, ctx->configValues, ConfigFieldId::RuptureMinForce);

    const float force = std::fabs(static_cast<double>(sample.forceN));
    if (!ctx->ruptureFilterReady) {
        ctx->ruptureFilteredForceN = force;
        ctx->ruptureFilterReady = true;
    } else {
        constexpr float EMA_ALPHA = 0.35f;
        ctx->ruptureFilteredForceN += EMA_ALPHA * (force - ctx->ruptureFilteredForceN);
    }
    if (ctx->ruptureFilteredForceN > ctx->rupturePeakForceN) {
        ctx->rupturePeakForceN = ctx->ruptureFilteredForceN;
    }

    const float peak = ctx->rupturePeakForceN;
    if (peak <= 0.0f || peak < minPeak) {
        ctx->ruptureCandidateStartSec = -1.0f;
        return false;
    }

    float drop = dropPercent;
    if (drop < 1.0f) drop = 1.0f;
    if (drop > 95.0f) drop = 95.0f;
    const float threshold = peak * (1.0f - drop / 100.0f);
    if (ctx->ruptureFilteredForceN > threshold) {
        ctx->ruptureCandidateStartSec = -1.0f;
        return false;
    }

    if (ctx->ruptureCandidateStartSec < 0.0f) {
        ctx->ruptureCandidateStartSec = sample.timeSec;
    }
    const float confirmSec = confirmMs > 0.0f ? confirmMs / 1000.0f : 0.0f;
    if (sample.timeSec - ctx->ruptureCandidateStartSec >= confirmSec) {
        LOG_I(TAG, "rupture detected: peak %.1f N, force %.1f N, drop %.1f%%, after %.0f ms",
              static_cast<double>(peak), static_cast<double>(ctx->ruptureFilteredForceN),
              static_cast<double>(100.0f * (peak - ctx->ruptureFilteredForceN) / peak),
              static_cast<double>((sample.timeSec - ctx->ruptureCandidateStartSec) * 1000.0f));
        return true;
    }
    return false;
}

void startRun(Context* ctx) {
    // A manual jog must not stay active while the acquisition starts; the test-screen jog buttons
    // are disabled for the duration of the run.
    ctx->motor.stop();
    ctx->testMotorActive = false;
    ctx->elapsedSec = 0.0f;
    ctx->nextSampleTime = 0.0f;
    ctx->lastTickMs = 0;
    ctx->lastFlushMs = lv_tick_get();
    ctx->lastPlotMs = 0;
    ctx->lastSample = Sample{};
    ctx->ruptureFilterReady = false;
    ctx->ruptureFilteredForceN = 0.0f;
    ctx->rupturePeakForceN = 0.0f;
    ctx->ruptureCandidateStartSec = -1.0f;

    const ConfigSchema schema = configSchemaFor(ctx->assay);
    const uint8_t stopMode = configChoice(schema, ctx->configValues, ConfigFieldId::StopMode);
    const StopMethod stopMethod = stopMethodFromIndex(stopMode);
    const float stopValue = configNumber(schema, ctx->configValues, ConfigFieldId::StopValue);
    // Time-controlled tests play the curve over the stop value; force/displacement-controlled tests
    // play a generous curve and end early when the reading reaches the target. The rupture test
    // only needs the curve to reach its falling branch, so the normal 5 s playback is enough.
    float duration = RUN_DURATION_SEC * 4.0f;
    if (stopMethod == StopMethod::Time) {
        duration = stopValue;
    } else if (stopMethod == StopMethod::Rupture) {
        duration = RUN_DURATION_SEC;
    }
    LoadCellProfile activeCell;
    if (ctx->cellProfileSelected < ctx->cellProfileCount) {
        activeCell = ctx->cellProfiles[ctx->cellProfileSelected];
        ctx->sensor.setLoadCell(activeCell.capacityKg, activeCell.sensitivityMvPerV);
    }
    ctx->sensor.begin(SensorAds1261::RATES[ctx->rateIndex], duration);
    ctx->plot.beginData(plotRangeFor(ctx->assay));

    const bool teacher = (ctx->mode == AccessMode::Teacher);
    ctx->runGeometry = specimenGeometryFor(ctx->assay, schema, ctx->configValues);
    const std::string subject = teacher ? "professor" : ctx->email;
    const std::string header = buildCsvHeader(ctx->assay, schema, ctx->configValues, activeCell,
                                              ctx->runGeometry, ctx->mode);
    ctx->csv.start(ctx->dataDirectory, subject, header);
    LOG_I(TAG, "start: assay %d, rate %u S/s, subject '%s', dir '%s', teacher report %d",
          static_cast<int>(ctx->assay), static_cast<unsigned>(SensorAds1261::RATES[ctx->rateIndex]),
          subject.c_str(), ctx->dataDirectory, teacher ? 1 : 0);

    ctx->running = true;
    updateStartButton(ctx);
    if (ctx->statusLabel) lv_label_set_text(ctx->statusLabel, tr("Recording"));

    const MotorDirection direction =
        configChoice(schema, ctx->configValues, ConfigFieldId::TestDirection) == 1
            ? MotorDirection::Down
            : MotorDirection::Up;
    if (ctx->motor.startTestMotion(direction)) {
        ctx->testMotorActive = true;
        LOG_I(TAG, "test motor: direction %s", direction == MotorDirection::Up ? "up" : "down");
        if (ctx->motor.mmPerRev() > 0.0f) {
            LOG_I(TAG, "test displacement: %.6f mm/rev from motor calibration",
                  static_cast<double>(ctx->motor.mmPerRev()));
        } else {
            LOG_W(TAG, "test displacement: motor not calibrated, X remains time-based");
        }
    } else {
        LOG_W(TAG, "test motor unavailable; running without automatic motion");
    }
}

void stopRun(Context* ctx) {
    LOG_I(TAG, "stop after %.1f s", static_cast<double>(ctx->elapsedSec));

    ctx->motor.stop();
    ctx->testMotorActive = false;

    const std::string csvName = ctx->csv.fileName();
    std::string csvPath;
    if (!csvName.empty() && ctx->dataDirectory[0] != '\0') {
        csvPath = std::string(ctx->dataDirectory) + "/" + csvName;
    }

    ctx->running = false;
    ctx->csv.stop();
    updateStartButton(ctx);

    if (ctx->statusLabel) lv_label_set_text(ctx->statusLabel, tr("Ready"));

    if (!csvPath.empty() && !ctx->email.empty()) {
        std::string subject = "Ensaio FlowLAB";
        if (!ctx->selectedEssay.empty()) {
            subject += " - ";
            subject += ctx->selectedEssay;
        }
        if (ctx->emailSender.send(csvPath, ctx->email, subject)) {
            if (ctx->statusLabel) lv_label_set_text(ctx->statusLabel, tr("Sending email..."));
        } else if (ctx->statusLabel) {
            lv_label_set_text(ctx->statusLabel, tr("Email busy"));
        }
    } else if (ctx->statusLabel) {
        lv_label_set_text(ctx->statusLabel, tr("Email not configured"));
    }
}

void updateEmailStatus(Context* ctx) {
    const EmailStatus status = ctx->emailSender.status();
    if (status == ctx->lastEmailStatus) return;
    ctx->lastEmailStatus = status;
    if (ctx->statusLabel == nullptr) return;

    switch (status) {
        case EmailStatus::Sending:
            lv_label_set_text(ctx->statusLabel, tr("Sending email..."));
            break;
        case EmailStatus::Sent:
            lv_label_set_text(ctx->statusLabel, tr("Email sent"));
            break;
        case EmailStatus::Failed:
            lv_label_set_text(ctx->statusLabel, tr("Email failed"));
            break;
        case EmailStatus::NoSecret:
            lv_label_set_text(ctx->statusLabel, tr("Email not configured"));
            break;
        case EmailStatus::Busy:
            lv_label_set_text(ctx->statusLabel, tr("Email busy"));
            break;
        case EmailStatus::Idle:
            break;
    }
}

// ── Callbacks ─────────────────────────────────────────────────────────────────

void updateMotorStatusLabel(Context* ctx) {
    if (ctx->motorStatusLabel == nullptr) return;
    const char* text = tr("Ready");
    switch (ctx->motor.state()) {
        case MotorState::Idle:
            text = tr("Ready");
            break;
        case MotorState::Jogging:
        case MotorState::Moving:
            text = tr("Moving");
            break;
        case MotorState::Emergency:
            text = tr("Emergency");
            break;
        case MotorState::Error:
            text = tr("Motor unavailable");
            break;
    }
    lv_label_set_text(ctx->motorStatusLabel, text);
}

void updateMotorRpmLabel(Context* ctx) {
    if (ctx->motorRpmLabel == nullptr) return;
    char buffer[48];
    snprintf(buffer, sizeof(buffer), "RPM: %.1f", static_cast<double>(ctx->motor.currentRpm()));
    lv_label_set_text(ctx->motorRpmLabel, buffer);
}

void updateMotorCalibrationLabel(Context* ctx) {
    if (ctx->motorCalibrationLabel == nullptr) return;
    char buffer[96];
    const float mmPerRev = ctx->motor.mmPerRev();
    if (mmPerRev > 0.0f) {
        snprintf(buffer, sizeof(buffer), "%s: %.5f mm/rev", tr("Calibration"),
                 static_cast<double>(mmPerRev));
    } else {
        snprintf(buffer, sizeof(buffer), "%s", tr("Not configured"));
    }
    lv_label_set_text(ctx->motorCalibrationLabel, buffer);
}

void onRefresh(lv_timer_t* timer) {
    auto* ctx = static_cast<Context*>(lv_timer_get_user_data(timer));
    if (ctx->root == nullptr) return;
    if (window_manager_get_state(ctx->window) != WINDOW_STATE_GRANTED) return;
    if (ctx->view == View::Settings && ctx->settingsTab == SettingsTab::Motor) {
        updateMotorStatusLabel(ctx);
    }
    if (!ctx->running) {
        updateEmailStatus(ctx);
        return;
    }

    const uint32_t startMs = lv_tick_get();
    const uint32_t now = lv_tick_get();
    float dt = (ctx->lastTickMs == 0) ? (1.0f / 30.0f) : static_cast<float>(now - ctx->lastTickMs) / 1000.0f;
    if (dt > 0.2f) dt = 0.2f; // long stall (app buried): don't lurch
    ctx->lastTickMs = now;

    const ConfigSchema schema = configSchemaFor(ctx->assay);
    const uint8_t stopMode = configChoice(schema, ctx->configValues, ConfigFieldId::StopMode);
    const StopMethod stopMethod = stopMethodFromIndex(stopMode);
    const float stopValue = configNumber(schema, ctx->configValues, ConfigFieldId::StopValue);

    const bool teacher = (ctx->mode == AccessMode::Teacher);

    // Generate the samples elapsed since the last tick, at the selected rate.
    int generated = 0;
    bool ruptureDetected = false;
    while (ctx->nextSampleTime <= ctx->elapsedSec + dt && generated++ < 5000) {
        Sample sample = ctx->sensor.next(ctx->nextSampleTime, ctx->assay);
        // When the test owns the motor and its mm/rev calibration exists, X is the distance the
        // calibrated motor has travelled. Otherwise the sensor's time-based X remains in use.
        if (ctx->testMotorActive && ctx->motor.mmPerRev() > 0.0f) {
            sample.displacementMm = ctx->motor.testDisplacementMm();
        }
        if (teacher) {
            ctx->csv.writeLine(buildTeacherCsvRow(sample, ctx->assay, ctx->runGeometry));
        } else {
            ctx->csv.write(sample.timeSec, sample.forceN, sample.displacementMm);
        }
        ctx->plot.addSample(sample);
        ctx->lastSample = sample;
        ctx->nextSampleTime += ctx->sensor.sampleIntervalSec();

        if (stopMethod == StopMethod::Rupture && updateRuptureDetection(ctx, sample)) {
            // The sample that crossed the threshold is the last one recorded: the rest of the
            // test would only be the force already gone.
            ctx->elapsedSec = sample.timeSec;
            ruptureDetected = true;
            break;
        }
    }
    const uint32_t afterSamplesMs = lv_tick_get();
    if (!ruptureDetected) ctx->elapsedSec += dt;

    // The flash write is queued only once per second: the kernel's file_ops queue allocates and may
    // wait on its worker, so it is kept off the hot path of the 30 FPS timer.
    if (now - ctx->lastFlushMs >= 1000) {
        ctx->csv.flush();
        ctx->lastFlushMs = now;
    }
    const uint32_t afterFlushMs = lv_tick_get();

    updateValueLabels(ctx);

    // The plot is a full-canvas redraw: 10 FPS is plenty for a 5 s curve and leaves the LVGL task
    // free to handle touch input (the UI froze when it was redrawn at the full 30 FPS).
    if (now - ctx->lastPlotMs >= PLOT_PERIOD_MS) {
        ctx->plot.render();
        ctx->lastPlotMs = now;
    }
    const uint32_t endMs = lv_tick_get();

    // Timing that only shows up when something is wrong: a slow phase here is what starves the
    // LVGL task (and freezes the buttons), so it is worth seeing in the log.
    const uint32_t samplesMs = afterSamplesMs - startMs;
    const uint32_t flushMs = afterFlushMs - afterSamplesMs;
    const uint32_t plotMs = endMs - afterFlushMs;
    if (samplesMs + flushMs + plotMs > 120) {
        LOG_W(TAG, "slow tick: %u samples in %u ms, flush %u ms, plot %u ms", static_cast<unsigned>(generated),
              static_cast<unsigned>(samplesMs), static_cast<unsigned>(flushMs), static_cast<unsigned>(plotMs));
    }

    // The test ends by itself: by time, force, displacement or rupture, according to the
    // configuration. The playback duration is an extra safety net so the run never goes on forever.
    bool finished = ruptureDetected;
    if (!finished) {
        switch (stopMethod) {
            case StopMethod::Time:
                finished = ctx->elapsedSec >= stopValue;
                break;
            case StopMethod::Force:
                finished = std::fabs(static_cast<double>(ctx->lastSample.forceN)) >= stopValue;
                break;
            case StopMethod::Displacement:
                finished = std::fabs(static_cast<double>(ctx->lastSample.displacementMm)) >= stopValue;
                break;
            case StopMethod::Rupture:
                break; // only the detector or the playback safety net ends it
        }
    }
    const float safetyLimit = ctx->sensor.isReal() ? ctx->maxTestTimeSec : ctx->sensor.durationSec();
    if (!finished && ctx->elapsedSec >= safetyLimit) finished = true;
    if (finished) {
        LOG_I(TAG, "run finished after %.1f s (rupture %d)", static_cast<double>(ctx->elapsedSec),
              ruptureDetected ? 1 : 0);
        stopRun(ctx);
        if (ctx->statusLabel) {
            lv_label_set_text(ctx->statusLabel, ruptureDetected ? tr("Rupture detected") : tr("Finished"));
        }
    }
}

void onViewTimer(lv_timer_t* timer) {
    auto* ctx = static_cast<Context*>(lv_timer_get_user_data(timer));
    ctx->viewTimer = nullptr;
    buildView(ctx);
}

void onBack(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    LOG_I(TAG, "back pressed on view %d", static_cast<int>(ctx->view));
    switch (ctx->view) {
        case View::Email:
            showView(ctx, View::ModeSelection);
            break;
        case View::AssaySelection:
            showView(ctx, View::Email);
            break;
        case View::Test:
            if (ctx->running) stopRun(ctx);
            showView(ctx, View::AssaySelection);
            break;
        case View::TestConfig:
            showView(ctx, View::Test);
            break;
        case View::Settings:
            ctx->motor.stop();
            ctx->motor.saveSettings();
            showView(ctx, View::ModeSelection);
            break;
        default:
            break;
    }
}

void onStudent(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    LOG_I(TAG, "student mode selected");
    ctx->mode = AccessMode::Student;
    showView(ctx, View::Email);
}

void onTeacher(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    LOG_I(TAG, "teacher mode selected");
    ctx->mode = AccessMode::Teacher;
    ctx->email.clear();
    showView(ctx, View::Email);
}

/** One of the two mode buttons: the asset's file name decides which mode it opens. */
void onModeButton(lv_event_t* event) {
    const ImageButton* asset = clickedAsset(event);
    if (asset == nullptr) return;
    LOG_I(TAG, "mode button clicked: %s", asset->fileName.c_str());
    if (isStudentAsset(asset->fileName)) {
        onStudent(event);
    } else {
        onTeacher(event);
    }
}

void onEmailContinue(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    const std::string email = trim(ctx->emailInput ? lv_textarea_get_text(ctx->emailInput) : "");
    if (email.empty()) {
        LOG_W(TAG, "continue pressed without an e-mail");
        if (ctx->emailErrorLabel) {
            lv_label_set_text(ctx->emailErrorLabel, tr("Email is required"));
            lv_obj_remove_flag(ctx->emailErrorLabel, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    LOG_I(TAG, "e-mail accepted (%u chars)", static_cast<unsigned>(email.size()));
    ctx->email = email;
    showView(ctx, View::AssaySelection);
}

/** One of the essay buttons: the asset's file name decides which test it opens. */
void onEssayButton(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    const ImageButton* asset = clickedAsset(event);
    if (asset == nullptr) return;

    ctx->selectedEssay = asset->label;
    // The selection grid uses half-size copies; the configuration screen shows the full artwork.
    ctx->selectedEssayAsset = asset;
    for (const ImageButton& candidate : ctx->essayButtons) {
        if (candidate.fileName == asset->fileName) {
            ctx->selectedEssayAsset = &candidate;
            break;
        }
    }
    // Every essay has its own simulated curve; only a file the app doesn't recognise ends up as
    // "Other", which shows the "not available yet" screen.
    const AssayType assay = assayTypeForName(asset->fileName);
    LOG_I(TAG, "essay button clicked: %s (assay %d)", asset->fileName.c_str(), static_cast<int>(assay));
    openTest(ctx, assay);
}

/** Fallback for a folder without artwork: open the two active tests. */
void onAssayTraction(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->selectedEssay.clear();
    ctx->selectedEssayAsset = nullptr;
    openTest(ctx, AssayType::Traction);
}

void onAssayFlexion(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->selectedEssay.clear();
    ctx->selectedEssayAsset = nullptr;
    openTest(ctx, AssayType::Flexure);
}

void onStartStop(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    LOG_I(TAG, "start/stop pressed (running %d)", ctx->running ? 1 : 0);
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
        ctx->sensor.begin(SensorAds1261::RATES[ctx->rateIndex], ctx->sensor.durationSec());
        LOG_I(TAG, "rate -> %u S/s", static_cast<unsigned>(SensorAds1261::RATES[ctx->rateIndex]));
    }
}

void onSettings(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    LOG_I(TAG, "settings pressed (assay %d)", static_cast<int>(ctx->assay));
    if (ctx->running) stopRun(ctx);
    showView(ctx, View::TestConfig);
}

void onOpenSettings(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    LOG_I(TAG, "app settings pressed");
    showView(ctx, View::Settings);
}

void onSaveSecret(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    const std::string secret = trim(ctx->secretInput ? lv_textarea_get_text(ctx->secretInput) : "");
    if (secret.size() < 16) {
        if (ctx->secretStatusLabel) lv_label_set_text(ctx->secretStatusLabel, tr("Secret too short"));
        return;
    }
    if (!EmailSender::saveSecret(secret.c_str())) {
        if (ctx->secretStatusLabel) lv_label_set_text(ctx->secretStatusLabel, tr("Could not save"));
        return;
    }
    ctx->emailSecretConfigured = true;
    if (ctx->secretInput) lv_textarea_set_text(ctx->secretInput, "");
    if (ctx->secretStatusLabel) lv_label_set_text(ctx->secretStatusLabel, tr("Configured"));
    LOG_I(TAG, "email relay secret saved");
}

/** Text shown for a registered load cell in the settings dropdown. */
std::string cellProfileLabel(const LoadCellProfile& profile) {
    char buffer[64];
    snprintf(buffer, sizeof(buffer), "%g kg - %g mV/V",
             static_cast<double>(profile.capacityKg), static_cast<double>(profile.sensitivityMvPerV));
    return std::string(buffer);
}

/** Rebuilds the selected-cell dropdown from the registered profiles. */
void refreshCellDropdown(Context* ctx) {
    if (ctx->cellDropdown == nullptr) return;
    if (ctx->cellProfileCount == 0) {
        ctx->cellProfiles[0] = LoadCellProfile{};
        ctx->cellProfileCount = 1;
    }
    if (ctx->cellProfileSelected >= ctx->cellProfileCount) {
        ctx->cellProfileSelected = static_cast<uint8_t>(ctx->cellProfileCount - 1);
    }

    std::string options;
    for (uint8_t i = 0; i < ctx->cellProfileCount; i++) {
        if (i > 0) options += '\n';
        options += cellProfileLabel(ctx->cellProfiles[i]);
    }
    lv_dropdown_set_options(ctx->cellDropdown, options.c_str());
    lv_dropdown_set_selected(ctx->cellDropdown, ctx->cellProfileSelected);
}

/** Copies the selected profile into the capacity/sensitivity fields. */
void syncCellInputs(Context* ctx) {
    if (ctx->cellProfileSelected >= ctx->cellProfileCount) return;
    const LoadCellProfile& profile = ctx->cellProfiles[ctx->cellProfileSelected];
    char buffer[24];
    if (ctx->cellCapacityInput != nullptr) {
        snprintf(buffer, sizeof(buffer), "%g", static_cast<double>(profile.capacityKg));
        lv_textarea_set_text(ctx->cellCapacityInput, buffer);
    }
    if (ctx->cellSensitivityInput != nullptr) {
        snprintf(buffer, sizeof(buffer), "%g", static_cast<double>(profile.sensitivityMvPerV));
        lv_textarea_set_text(ctx->cellSensitivityInput, buffer);
    }
}

/** Parses a positive number typed in a settings textarea. */
bool parsePositiveField(const char* text, float& out) {
    if (text == nullptr) return false;
    char buffer[24];
    snprintf(buffer, sizeof(buffer), "%s", text);
    for (char* p = buffer; *p != '\0'; p++) {
        if (*p == ',') *p = '.';
    }
    char* end = nullptr;
    const float value = strtof(buffer, &end);
    if (end == buffer || !(value > 0.0f)) return false;
    while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') end++;
    if (*end != '\0') return false;
    out = value;
    return true;
}

void showSettingsTab(Context* ctx) {
    if (ctx->settingsEmailPanel == nullptr || ctx->settingsCellPanel == nullptr ||
        ctx->settingsMotorPanel == nullptr) {
        return;
    }

    if (ctx->settingsTab == SettingsTab::Email) {
        lv_obj_remove_flag(ctx->settingsEmailPanel, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ctx->settingsEmailPanel, LV_OBJ_FLAG_HIDDEN);
    }
    if (ctx->settingsTab == SettingsTab::LoadCell) {
        lv_obj_remove_flag(ctx->settingsCellPanel, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ctx->settingsCellPanel, LV_OBJ_FLAG_HIDDEN);
    }
    if (ctx->settingsTab == SettingsTab::Motor) {
        lv_obj_remove_flag(ctx->settingsMotorPanel, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ctx->settingsMotorPanel, LV_OBJ_FLAG_HIDDEN);
    }
}

void onSettingsTabChanged(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    if (ctx->settingsTabs == nullptr) return;

    const SettingsTab previous = ctx->settingsTab;
    ctx->settingsTab = static_cast<SettingsTab>(lvgl_tabs_get_selected(ctx->settingsTabs));
    if (previous == SettingsTab::Motor && ctx->settingsTab != SettingsTab::Motor) {
        ctx->motor.stop();
        ctx->motor.saveSettings();
    }

    showSettingsTab(ctx);

    if (ctx->settingsTab == SettingsTab::Motor) {
        updateMotorStatusLabel(ctx);
        updateMotorRpmLabel(ctx);
        updateMotorCalibrationLabel(ctx);
    }
}

void onCellMaxTimeChanged(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    float minutes = 0.0f;
    if (ctx->cellMaxTimeInput == nullptr ||
        !parsePositiveField(lv_textarea_get_text(ctx->cellMaxTimeInput), minutes)) {
        return;
    }
    const float seconds = minutes * 60.0f;
    if (seconds < MIN_MAX_TEST_TIME_SEC || seconds > MAX_MAX_TEST_TIME_SEC) return;
    ctx->maxTestTimeSec = seconds;
    if (!saveMaxTestTimeSec(seconds)) {
        if (ctx->cellStatusLabel) lv_label_set_text(ctx->cellStatusLabel, tr("Could not save"));
        return;
    }
    if (ctx->cellStatusLabel) lv_label_set_text(ctx->cellStatusLabel, tr("Configured"));
    LOG_I(TAG, "max test time -> %.1f min", static_cast<double>(minutes));
}

void onCellSelected(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    if (ctx->cellDropdown == nullptr) return;
    const uint32_t index = lv_dropdown_get_selected(ctx->cellDropdown);
    if (index >= ctx->cellProfileCount) return;
    ctx->cellProfileSelected = static_cast<uint8_t>(index);
    syncCellInputs(ctx);
    saveCellProfiles(ctx->cellProfiles, ctx->cellProfileCount, ctx->cellProfileSelected);
    if (ctx->cellStatusLabel) lv_label_set_text(ctx->cellStatusLabel, tr("Configured"));
    const LoadCellProfile& profile = ctx->cellProfiles[ctx->cellProfileSelected];
    LOG_I(TAG, "load cell selected: %.3g kg, %.3g mV/V",
          static_cast<double>(profile.capacityKg), static_cast<double>(profile.sensitivityMvPerV));
}

void onRegisterCell(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    float capacityKg = 0.0f;
    float sensitivityMvPerV = 0.0f;
    const bool capacityOk = parsePositiveField(
        ctx->cellCapacityInput ? lv_textarea_get_text(ctx->cellCapacityInput) : nullptr, capacityKg);
    const bool sensitivityOk = parsePositiveField(
        ctx->cellSensitivityInput ? lv_textarea_get_text(ctx->cellSensitivityInput) : nullptr, sensitivityMvPerV);
    if (!capacityOk || !sensitivityOk || capacityKg > 100000.0f || sensitivityMvPerV > 10.0f) {
        if (ctx->cellStatusLabel) lv_label_set_text(ctx->cellStatusLabel, tr("Invalid value"));
        return;
    }

    int found = -1;
    for (uint8_t i = 0; i < ctx->cellProfileCount; i++) {
        const LoadCellProfile& profile = ctx->cellProfiles[i];
        if (std::fabs(profile.capacityKg - capacityKg) < 0.0005f &&
            std::fabs(profile.sensitivityMvPerV - sensitivityMvPerV) < 0.0005f) {
            found = static_cast<int>(i);
            break;
        }
    }
    if (found < 0) {
        if (ctx->cellProfileCount >= MAX_LOAD_CELL_PROFILES) {
            if (ctx->cellStatusLabel) lv_label_set_text(ctx->cellStatusLabel, tr("Limit reached"));
            return;
        }
        found = static_cast<int>(ctx->cellProfileCount);
        LoadCellProfile profile;
        profile.capacityKg = capacityKg;
        profile.sensitivityMvPerV = sensitivityMvPerV;
        ctx->cellProfiles[ctx->cellProfileCount] = profile;
        ctx->cellProfileCount++;
    }
    ctx->cellProfileSelected = static_cast<uint8_t>(found);
    refreshCellDropdown(ctx);
    syncCellInputs(ctx);
    if (!saveCellProfiles(ctx->cellProfiles, ctx->cellProfileCount, ctx->cellProfileSelected)) {
        if (ctx->cellStatusLabel) lv_label_set_text(ctx->cellStatusLabel, tr("Could not save"));
        return;
    }
    if (ctx->cellStatusLabel) lv_label_set_text(ctx->cellStatusLabel, tr("Configured"));
    LOG_I(TAG, "load cell registered: %.3g kg, %.3g mV/V (%u profiles)",
          static_cast<double>(capacityKg), static_cast<double>(sensitivityMvPerV),
          static_cast<unsigned>(ctx->cellProfileCount));
}

void onMotorUpPressed(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->motor.jogStart(MotorDirection::Up);
    updateMotorStatusLabel(ctx);
}

void onMotorUpReleased(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->motor.jogStop();
    updateMotorStatusLabel(ctx);
}

void onMotorDownPressed(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->motor.jogStart(MotorDirection::Down);
    updateMotorStatusLabel(ctx);
}

void onMotorDownReleased(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->motor.jogStop();
    updateMotorStatusLabel(ctx);
}

void onMotorEmergency(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    ctx->motor.emergencyStop();
    if (ctx->running) {
        stopRun(ctx);
        // stopRun() normally stops the motor with CMD_IDLE; restore the emergency state.
        ctx->motor.emergencyStop();
        if (ctx->statusLabel) lv_label_set_text(ctx->statusLabel, tr("Emergency"));
    }
    updateMotorStatusLabel(ctx);
}

void onMotorFrequencyChanged(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    float value = 0.0f;
    if (ctx->motorFrequencyInput != nullptr &&
        parsePositiveField(lv_textarea_get_text(ctx->motorFrequencyInput), value)) {
        const uint32_t hz = static_cast<uint32_t>(value + 0.5f);
        if (hz >= MotorController::MIN_FREQUENCY_HZ && hz <= MotorController::MAX_FREQUENCY_HZ) {
            ctx->motor.setFrequencyHz(hz);
            ctx->motor.saveSettings();
        }
    }
    updateMotorRpmLabel(ctx);
}

void onMotorPulsesChanged(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    float value = 0.0f;
    if (ctx->motorPulsesInput != nullptr &&
        parsePositiveField(lv_textarea_get_text(ctx->motorPulsesInput), value)) {
        const uint32_t ppr = static_cast<uint32_t>(value + 0.5f);
        if (ppr >= 1 && ppr <= 1000000) {
            ctx->motor.setPulsesPerRev(ppr);
            ctx->motor.saveSettings();
        }
    }
    updateMotorRpmLabel(ctx);
}

void onMotorMove(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    float revolutions = 0.0f;
    if (ctx->motorRevolutionsInput == nullptr ||
        !parsePositiveField(lv_textarea_get_text(ctx->motorRevolutionsInput), revolutions)) {
        if (ctx->motorMessageLabel) lv_label_set_text(ctx->motorMessageLabel, tr("Invalid value"));
        return;
    }

    const uint32_t directionIndex =
        ctx->motorDirectionDropdown != nullptr ? lv_dropdown_get_selected(ctx->motorDirectionDropdown) : 0;
    const MotorDirection direction = directionIndex == 0 ? MotorDirection::Up : MotorDirection::Down;
    if (!ctx->motor.moveRevolutions(direction, revolutions)) {
        if (ctx->motorMessageLabel) lv_label_set_text(ctx->motorMessageLabel, tr("Invalid value"));
        return;
    }
    if (ctx->motorMessageLabel) lv_label_set_text(ctx->motorMessageLabel, "");
    updateMotorStatusLabel(ctx);
}

void onMotorCalibrate(lv_event_t* event) {
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    float revolutions = 0.0f;
    float measuredMm = 0.0f;
    const bool revolutionsOk = ctx->motorRevolutionsInput != nullptr &&
        parsePositiveField(lv_textarea_get_text(ctx->motorRevolutionsInput), revolutions);
    const bool measuredOk = ctx->motorMeasuredInput != nullptr &&
        parsePositiveField(lv_textarea_get_text(ctx->motorMeasuredInput), measuredMm);
    if (!revolutionsOk || !measuredOk) {
        if (ctx->motorMessageLabel) lv_label_set_text(ctx->motorMessageLabel, tr("Invalid value"));
        return;
    }

    ctx->motor.setMmPerRev(measuredMm / revolutions);
    if (!ctx->motor.saveSettings()) {
        if (ctx->motorMessageLabel) lv_label_set_text(ctx->motorMessageLabel, tr("Could not save"));
        return;
    }
    updateMotorCalibrationLabel(ctx);
    if (ctx->motorMessageLabel) lv_label_set_text(ctx->motorMessageLabel, tr("Configured"));
}

void onConfigChanged(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    auto* dropdown = static_cast<lv_obj_t*>(lv_event_get_target_obj(event));
    const uintptr_t fieldIndex = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(dropdown));
    if (fieldIndex >= ctx->configFieldCount) return;

    const ConfigSchema schema = configSchemaFor(ctx->assay);
    const ConfigField& field = schema.fields[fieldIndex];
    const uint8_t newIndex = static_cast<uint8_t>(lv_dropdown_get_selected(dropdown));
    const uint8_t oldIndex = ctx->configValues[fieldIndex].index;
    if (field.id == ConfigFieldId::StopMode && newIndex != oldIndex) {
        const int stopValueIdx = configFieldIndex(schema, ConfigFieldId::StopValue);
        if (stopValueIdx >= 0) {
            if (oldIndex < STOP_METHOD_COUNT) {
                ctx->stopMethodValues[oldIndex] = ctx->configValues[stopValueIdx].number;
            }
            ctx->configValues[fieldIndex].index = newIndex;
            if (newIndex < STOP_METHOD_COUNT) {
                const float value = ctx->stopMethodValues[newIndex];
                ctx->configValues[stopValueIdx].number = value;
                syncConfigNumberWidget(ctx, static_cast<uint8_t>(stopValueIdx));
            }
        }
    }
    ctx->configValues[fieldIndex].index = newIndex;
    updateConfigArea(ctx);
    updateDimFields(ctx);
    storeAssayConfigCache(ctx);
    saveAssayConfig(ctx->assay, schema, ctx->configValues, ctx->stopMethodValues);
}

void onConfigNumberChanged(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) return;
    auto* ctx = static_cast<Context*>(lv_event_get_user_data(event));
    auto* textarea = static_cast<lv_obj_t*>(lv_event_get_target_obj(event));
    const uintptr_t fieldIndex = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(textarea));
    if (fieldIndex >= ctx->configFieldCount) return;

    const ConfigSchema schema = configSchemaFor(ctx->assay);
    const ConfigField& field = schema.fields[fieldIndex];

    const char* text = lv_textarea_get_text(textarea);
    char buffer[16];
    snprintf(buffer, sizeof(buffer), "%s", text != nullptr ? text : "");
    for (char* p = buffer; *p != '\0'; p++) {
        if (*p == ',') *p = '.';
    }
    char* end = nullptr;
    const float value = strtof(buffer, &end);

    float min = field.min;
    float max = field.max;
    if (field.id == ConfigFieldId::StopValue &&
        stopMethodFromIndex(configChoice(schema, ctx->configValues, ConfigFieldId::StopMode)) == StopMethod::Rupture) {
        min = 1.0f;
        max = 95.0f;
    }
    if (end != buffer && value >= min && value <= max) {
        ctx->configValues[fieldIndex].number = value;
        updateConfigArea(ctx);
        storeAssayConfigCache(ctx);
        saveAssayConfig(ctx->assay, schema, ctx->configValues, ctx->stopMethodValues);
    }
}

/** Sets the on-screen keyboard's mode (e.g. numeric for the dimension fields). */
void setKeyboardMode(lv_keyboard_mode_t mode) {
    LvglSoftwareKeyboard* keyboard = lvgl_software_keyboard_get_last();
    if (keyboard != nullptr && keyboard->object != nullptr) {
        lv_keyboard_set_mode(keyboard->object, mode);
    }
}

/** Numeric fields show the on-screen keyboard in number mode. */
void onNumericFieldFocused(lv_event_t* event) {
    (void)event;
    setKeyboardMode(LV_KEYBOARD_MODE_NUMBER);
}

/** Text fields (e.g. the e-mail) restore the regular text keyboard. */
void onTextAreaFocused(lv_event_t* event) {
    (void)event;
    setKeyboardMode(LV_KEYBOARD_MODE_TEXT_LOWER);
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
    LOG_I(TAG, "show view %d (mode %d, running %d)", static_cast<int>(view),
          static_cast<int>(ctx->mode), ctx->running ? 1 : 0);
    ctx->view = view;
    if (ctx->viewTimer == nullptr) {
        ctx->viewTimer = lv_timer_create(onViewTimer, 0, ctx);
        lv_timer_set_repeat_count(ctx->viewTimer, 1);
    } else {
        LOG_W(TAG, "a view change is already queued");
    }
}

/** Two big image buttons, one per mode, with the label under each one. */
void buildModeSelection(Context* ctx) {
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* subtitle = lv_label_create(ctx->content);
    lv_label_set_text(subtitle, tr("Choose the mode"));

    if (ctx->modeButtons.empty()) {
        // No artwork in assets/btns_mode: keep the app usable with plain text buttons.
        makeButton(ctx->content, tr("Student mode"), onStudent, ctx, LV_PCT(85));
        makeButton(ctx->content, tr("Teacher mode"), onTeacher, ctx, LV_PCT(85));
        return;
    }

    // The two buttons share one art box, sized to the largest artwork so nothing gets clipped.
    lv_coord_t artWidth = 0;
    lv_coord_t artHeight = 0;
    for (const ImageButton& asset : ctx->modeButtons) {
        if (asset.image.header.w > artWidth) artWidth = asset.image.header.w;
        if (asset.image.header.h > artHeight) artHeight = asset.image.header.h;
    }
    if (artWidth <= 0) artWidth = MODE_ART_WIDTH;
    if (artHeight <= 0) artHeight = MODE_ART_HEIGHT;

    lv_obj_t* row = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(row);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, MODE_GAP, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    // Explicit height: a row that sized itself from its content was measured before the tiles got
    // their real size, ended up shorter than them and clipped the artwork at the top and bottom.
    const lv_coord_t tileHeight = artHeight + LABEL_HEIGHT + 2 * TILE_PAD + 4;
    lv_obj_set_height(row, tileHeight);

    for (const ImageButton& asset : ctx->modeButtons) {
        const char* label = isStudentAsset(asset.fileName) ? tr("Student") : tr("Teacher");
        makeImageTile(row, asset, label, artWidth, artHeight, onModeButton, ctx, true);
    }
    LOG_I(TAG, "mode screen: %u buttons, art box %dx%d, row height %d",
          static_cast<unsigned>(ctx->modeButtons.size()), static_cast<int>(artWidth),
          static_cast<int>(artHeight), static_cast<int>(tileHeight));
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
    lv_obj_add_event_cb(ctx->emailInput, onTextAreaFocused, LV_EVENT_FOCUSED, nullptr);

    ctx->emailErrorLabel = lv_label_create(ctx->content);
    lv_label_set_text(ctx->emailErrorLabel, tr("Email is required"));
    lv_obj_add_flag(ctx->emailErrorLabel, LV_OBJ_FLAG_HIDDEN);

    makeButton(ctx->content, tr("Continue"), onEmailContinue, ctx, LV_PCT(60));
}

/** Up / Down / Emergency image-button row, shared by the motor tab and the test screen. */
lv_obj_t* buildMotorControlsRow(Context* ctx, lv_obj_t* parent, lv_obj_t** upOut, lv_obj_t** downOut) {
    lv_obj_t* buttonRow = makeRow(parent);
    lv_obj_set_style_pad_column(buttonRow, TILE_GAP, 0);
    lv_obj_set_flex_align(buttonRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(buttonRow, LV_OBJ_FLAG_SCROLLABLE);

    const ImageButton* upAsset = findImageButton(ctx->motorButtons, "Subir.svg");
    const ImageButton* downAsset = findImageButton(ctx->motorButtons, "Descer.svg");
    const ImageButton* emergencyAsset = findImageButton(ctx->motorButtons, "Emergencia.svg");

    lv_obj_t* upButton = nullptr;
    lv_obj_t* downButton = nullptr;
    if (upAsset != nullptr && downAsset != nullptr && emergencyAsset != nullptr) {
        upButton = makeImageTile(buttonRow, *upAsset, tr("Up"), MOTOR_ART_WIDTH, MOTOR_ART_HEIGHT, nullptr, ctx);
        lv_obj_add_event_cb(upButton, onMotorUpPressed, LV_EVENT_PRESSED, ctx);
        lv_obj_add_event_cb(upButton, onMotorUpReleased, LV_EVENT_RELEASED, ctx);
        lv_obj_add_event_cb(upButton, onMotorUpReleased, LV_EVENT_PRESS_LOST, ctx);

        downButton = makeImageTile(buttonRow, *downAsset, tr("Down"), MOTOR_ART_WIDTH, MOTOR_ART_HEIGHT,
                                   nullptr, ctx);
        lv_obj_add_event_cb(downButton, onMotorDownPressed, LV_EVENT_PRESSED, ctx);
        lv_obj_add_event_cb(downButton, onMotorDownReleased, LV_EVENT_RELEASED, ctx);
        lv_obj_add_event_cb(downButton, onMotorDownReleased, LV_EVENT_PRESS_LOST, ctx);

        lv_obj_t* emergencyButton = makeImageTile(buttonRow, *emergencyAsset, tr("Emergency"),
                                                  MOTOR_ART_WIDTH, MOTOR_ART_HEIGHT, nullptr, ctx);
        if (lv_obj_get_child_count(emergencyButton) >= 2) {
            lv_obj_t* emergencyLabel = lv_obj_get_child(emergencyButton, 1);
            if (emergencyLabel != nullptr) {
                lv_obj_set_style_text_font(emergencyLabel, lvgl_get_text_font(FONT_SIZE_SMALL), 0);
            }
        }
        lv_obj_add_event_cb(emergencyButton, onMotorEmergency, LV_EVENT_PRESSED, ctx);
    } else {
        upButton = makeButton(buttonRow, tr("Up"), nullptr, ctx, LV_PCT(30));
        lv_obj_add_event_cb(upButton, onMotorUpPressed, LV_EVENT_PRESSED, ctx);
        lv_obj_add_event_cb(upButton, onMotorUpReleased, LV_EVENT_RELEASED, ctx);
        lv_obj_add_event_cb(upButton, onMotorUpReleased, LV_EVENT_PRESS_LOST, ctx);
        downButton = makeButton(buttonRow, tr("Down"), nullptr, ctx, LV_PCT(30));
        lv_obj_add_event_cb(downButton, onMotorDownPressed, LV_EVENT_PRESSED, ctx);
        lv_obj_add_event_cb(downButton, onMotorDownReleased, LV_EVENT_RELEASED, ctx);
        lv_obj_add_event_cb(downButton, onMotorDownReleased, LV_EVENT_PRESS_LOST, ctx);
        lv_obj_t* emergencyButton = makeButton(buttonRow, tr("Emergency"), nullptr, ctx, LV_PCT(30));
        lv_obj_add_event_cb(emergencyButton, onMotorEmergency, LV_EVENT_PRESSED, ctx);
    }

    if (upOut != nullptr) *upOut = upButton;
    if (downOut != nullptr) *downOut = downButton;
    return buttonRow;
}

void buildSettings(Context* ctx) {
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    ctx->settingsTabs = lvgl_tabs_create(ctx->content);
    lv_obj_set_width(ctx->settingsTabs, LV_PCT(100));
    lvgl_tabs_add_tab(ctx->settingsTabs, tr("Email"));
    lvgl_tabs_add_tab(ctx->settingsTabs, tr("Load Cell"));
    lvgl_tabs_add_tab(ctx->settingsTabs, tr("Driver Motor"));
    lv_obj_add_event_cb(ctx->settingsTabs, onSettingsTabChanged, LV_EVENT_VALUE_CHANGED, ctx);

    ctx->settingsEmailPanel = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(ctx->settingsEmailPanel);
    lv_obj_set_width(ctx->settingsEmailPanel, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->settingsEmailPanel, 1);
    lv_obj_set_flex_flow(ctx->settingsEmailPanel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ctx->settingsEmailPanel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(ctx->settingsEmailPanel, 8, 0);
    lv_obj_set_style_pad_row(ctx->settingsEmailPanel, 6, 0);

    // ── E-mail tab (the existing SHARED_SECRET configuration) ─────────────────
    lv_obj_t* title = lv_label_create(ctx->settingsEmailPanel);
    lv_label_set_text(title, tr("Email configuration"));

    lv_obj_t* help = lv_label_create(ctx->settingsEmailPanel);
    lv_label_set_text(help, tr("Enter only the SHARED_SECRET from the Google relay."));
    lv_obj_set_width(help, LV_PCT(85));
    lv_label_set_long_mode(help, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(help, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t* secretLabel = lv_label_create(ctx->settingsEmailPanel);
    lv_label_set_text(secretLabel, "SHARED_SECRET");

    ctx->secretInput = lv_textarea_create(ctx->settingsEmailPanel);
    lv_obj_set_width(ctx->secretInput, LV_PCT(85));
    lv_textarea_set_one_line(ctx->secretInput, true);
    lv_textarea_set_password_mode(ctx->secretInput, true);
    lv_textarea_set_placeholder_text(ctx->secretInput, tr("Paste the secret here"));
    lv_textarea_set_max_length(ctx->secretInput, 160);
    lv_obj_add_event_cb(ctx->secretInput, onTextAreaFocused, LV_EVENT_FOCUSED, nullptr);

    ctx->secretStatusLabel = lv_label_create(ctx->settingsEmailPanel);
    lv_label_set_text(ctx->secretStatusLabel, ctx->emailSecretConfigured ? tr("Configured") : tr("Not configured"));

    makeButton(ctx->settingsEmailPanel, tr("Save"), onSaveSecret, ctx, LV_PCT(60));

    // ── Load-cell tab ─────────────────────────────────────────────────────────
    ctx->settingsCellPanel = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(ctx->settingsCellPanel);
    lv_obj_set_width(ctx->settingsCellPanel, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->settingsCellPanel, 1);
    lv_obj_set_flex_flow(ctx->settingsCellPanel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ctx->settingsCellPanel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(ctx->settingsCellPanel, 8, 0);
    lv_obj_set_style_pad_row(ctx->settingsCellPanel, 4, 0);

    lv_obj_t* cellTitle = lv_label_create(ctx->settingsCellPanel);
    lv_label_set_text(cellTitle, tr("Load cell configuration"));

    lv_obj_t* selectorLabel = lv_label_create(ctx->settingsCellPanel);
    lv_label_set_text(selectorLabel, tr("Registered load cells"));

    ctx->cellDropdown = lv_dropdown_create(ctx->settingsCellPanel);
    lv_obj_set_width(ctx->cellDropdown, LV_PCT(80));
    lv_obj_add_event_cb(ctx->cellDropdown, onCellSelected, LV_EVENT_VALUE_CHANGED, ctx);
    refreshCellDropdown(ctx);

    lv_obj_t* capacityLabel = lv_label_create(ctx->settingsCellPanel);
    lv_label_set_text(capacityLabel, tr("Capacity"));
    lv_obj_t* capacityRow = makeRow(ctx->settingsCellPanel);
    lv_obj_set_width(capacityRow, LV_PCT(80));
    lv_obj_set_style_pad_column(capacityRow, 6, 0);
    ctx->cellCapacityInput = lv_textarea_create(capacityRow);
    lv_textarea_set_one_line(ctx->cellCapacityInput, true);
    lv_textarea_set_accepted_chars(ctx->cellCapacityInput, "0123456789.-");
    lv_textarea_set_max_length(ctx->cellCapacityInput, 12);
    lv_obj_set_flex_grow(ctx->cellCapacityInput, 1);
    lv_obj_add_event_cb(ctx->cellCapacityInput, onNumericFieldFocused, LV_EVENT_FOCUSED, nullptr);
    lv_obj_t* capacityUnit = lv_label_create(capacityRow);
    lv_label_set_text(capacityUnit, "kg");

    lv_obj_t* sensitivityLabel = lv_label_create(ctx->settingsCellPanel);
    lv_label_set_text(sensitivityLabel, tr("Sensitivity"));
    lv_obj_t* sensitivityRow = makeRow(ctx->settingsCellPanel);
    lv_obj_set_width(sensitivityRow, LV_PCT(80));
    lv_obj_set_style_pad_column(sensitivityRow, 6, 0);
    ctx->cellSensitivityInput = lv_textarea_create(sensitivityRow);
    lv_textarea_set_one_line(ctx->cellSensitivityInput, true);
    lv_textarea_set_accepted_chars(ctx->cellSensitivityInput, "0123456789.-");
    lv_textarea_set_max_length(ctx->cellSensitivityInput, 12);
    lv_obj_set_flex_grow(ctx->cellSensitivityInput, 1);
    lv_obj_add_event_cb(ctx->cellSensitivityInput, onNumericFieldFocused, LV_EVENT_FOCUSED, nullptr);
    lv_obj_t* sensitivityUnit = lv_label_create(sensitivityRow);
    lv_label_set_text(sensitivityUnit, "mV/V");

    lv_obj_t* maxTimeLabel = lv_label_create(ctx->settingsCellPanel);
    lv_label_set_text(maxTimeLabel, tr("Maximum test time"));
    lv_obj_t* maxTimeRow = makeRow(ctx->settingsCellPanel);
    lv_obj_set_width(maxTimeRow, LV_PCT(80));
    lv_obj_set_style_pad_column(maxTimeRow, 6, 0);
    ctx->cellMaxTimeInput = lv_textarea_create(maxTimeRow);
    lv_textarea_set_one_line(ctx->cellMaxTimeInput, true);
    lv_textarea_set_accepted_chars(ctx->cellMaxTimeInput, "0123456789.");
    lv_textarea_set_max_length(ctx->cellMaxTimeInput, 10);
    lv_obj_set_flex_grow(ctx->cellMaxTimeInput, 1);
    char maxTimeBuffer[24];
    snprintf(maxTimeBuffer, sizeof(maxTimeBuffer), "%g",
             static_cast<double>(ctx->maxTestTimeSec / 60.0f));
    lv_textarea_set_text(ctx->cellMaxTimeInput, maxTimeBuffer);
    lv_obj_add_event_cb(ctx->cellMaxTimeInput, onCellMaxTimeChanged, LV_EVENT_VALUE_CHANGED, ctx);
    lv_obj_add_event_cb(ctx->cellMaxTimeInput, onNumericFieldFocused, LV_EVENT_FOCUSED, nullptr);
    lv_obj_t* maxTimeUnit = lv_label_create(maxTimeRow);
    lv_label_set_text(maxTimeUnit, "min");

    makeButton(ctx->settingsCellPanel, tr("Register"), onRegisterCell, ctx, LV_PCT(60));

    ctx->cellStatusLabel = lv_label_create(ctx->settingsCellPanel);
    lv_label_set_text(ctx->cellStatusLabel, tr("Configured"));
    syncCellInputs(ctx);

    // ── Motor driver tab ──────────────────────────────────────────────────────
    ctx->settingsMotorPanel = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(ctx->settingsMotorPanel);
    lv_obj_set_width(ctx->settingsMotorPanel, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->settingsMotorPanel, 1);
    lv_obj_set_flex_flow(ctx->settingsMotorPanel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ctx->settingsMotorPanel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(ctx->settingsMotorPanel, 8, 0);
    lv_obj_set_style_pad_row(ctx->settingsMotorPanel, 4, 0);

    lv_obj_t* motorTitle = lv_label_create(ctx->settingsMotorPanel);
    lv_label_set_text(motorTitle, tr("Driver Motor"));

    buildMotorControlsRow(ctx, ctx->settingsMotorPanel, nullptr, nullptr);

    ctx->motorStatusLabel = lv_label_create(ctx->settingsMotorPanel);
    updateMotorStatusLabel(ctx);

    // Frequency and pulses/rev: two compact fields side by side, centred instead of stretching
    // to the panel edges.
    lv_obj_t* paramsRow = lv_obj_create(ctx->settingsMotorPanel);
    lv_obj_remove_style_all(paramsRow);
    lv_obj_set_size(paramsRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(paramsRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(paramsRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(paramsRow, 20, 0);
    lv_obj_remove_flag(paramsRow, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* frequencyBlock = lv_obj_create(paramsRow);
    lv_obj_remove_style_all(frequencyBlock);
    lv_obj_set_size(frequencyBlock, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(frequencyBlock, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(frequencyBlock, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(frequencyBlock, 4, 0);
    lv_obj_remove_flag(frequencyBlock, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* frequencyLabel = lv_label_create(frequencyBlock);
    lv_label_set_text(frequencyLabel, tr("Frequency"));
    lv_obj_t* frequencyRow = lv_obj_create(frequencyBlock);
    lv_obj_remove_style_all(frequencyRow);
    lv_obj_set_size(frequencyRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(frequencyRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(frequencyRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(frequencyRow, 4, 0);
    lv_obj_remove_flag(frequencyRow, LV_OBJ_FLAG_SCROLLABLE);
    ctx->motorFrequencyInput = lv_textarea_create(frequencyRow);
    lv_obj_set_width(ctx->motorFrequencyInput, 90);
    lv_textarea_set_one_line(ctx->motorFrequencyInput, true);
    lv_textarea_set_accepted_chars(ctx->motorFrequencyInput, "0123456789");
    lv_textarea_set_max_length(ctx->motorFrequencyInput, 10);
    char numberBuffer[24];
    snprintf(numberBuffer, sizeof(numberBuffer), "%u", static_cast<unsigned>(ctx->motor.frequencyHz()));
    lv_textarea_set_text(ctx->motorFrequencyInput, numberBuffer);
    lv_obj_add_event_cb(ctx->motorFrequencyInput, onMotorFrequencyChanged, LV_EVENT_VALUE_CHANGED, ctx);
    lv_obj_add_event_cb(ctx->motorFrequencyInput, onNumericFieldFocused, LV_EVENT_FOCUSED, nullptr);
    lv_obj_t* frequencyUnit = lv_label_create(frequencyRow);
    lv_label_set_text(frequencyUnit, "Hz");

    lv_obj_t* pulsesBlock = lv_obj_create(paramsRow);
    lv_obj_remove_style_all(pulsesBlock);
    lv_obj_set_size(pulsesBlock, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(pulsesBlock, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(pulsesBlock, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(pulsesBlock, 4, 0);
    lv_obj_remove_flag(pulsesBlock, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* pulsesLabel = lv_label_create(pulsesBlock);
    lv_label_set_text(pulsesLabel, tr("Pulses per revolution"));
    lv_obj_t* pulsesRow = lv_obj_create(pulsesBlock);
    lv_obj_remove_style_all(pulsesRow);
    lv_obj_set_size(pulsesRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(pulsesRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pulsesRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pulsesRow, 4, 0);
    lv_obj_remove_flag(pulsesRow, LV_OBJ_FLAG_SCROLLABLE);
    ctx->motorPulsesInput = lv_textarea_create(pulsesRow);
    lv_obj_set_width(ctx->motorPulsesInput, 90);
    lv_textarea_set_one_line(ctx->motorPulsesInput, true);
    lv_textarea_set_accepted_chars(ctx->motorPulsesInput, "0123456789");
    lv_textarea_set_max_length(ctx->motorPulsesInput, 10);
    snprintf(numberBuffer, sizeof(numberBuffer), "%u", static_cast<unsigned>(ctx->motor.pulsesPerRev()));
    lv_textarea_set_text(ctx->motorPulsesInput, numberBuffer);
    lv_obj_add_event_cb(ctx->motorPulsesInput, onMotorPulsesChanged, LV_EVENT_VALUE_CHANGED, ctx);
    lv_obj_add_event_cb(ctx->motorPulsesInput, onNumericFieldFocused, LV_EVENT_FOCUSED, nullptr);
    lv_obj_t* pulsesUnit = lv_label_create(pulsesRow);
    lv_label_set_text(pulsesUnit, "pulse/rev");

    lv_obj_t* rpmRow = lv_obj_create(ctx->settingsMotorPanel);
    lv_obj_remove_style_all(rpmRow);
    lv_obj_set_size(rpmRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(rpmRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rpmRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(rpmRow, 12, 0);
    lv_obj_remove_flag(rpmRow, LV_OBJ_FLAG_SCROLLABLE);
    ctx->motorRpmLabel = lv_label_create(rpmRow);
    updateMotorRpmLabel(ctx);
    lv_obj_t* rangeLabel = lv_label_create(rpmRow);
    lv_label_set_text(rangeLabel, tr("Pulse range: 1 Hz to 200 kHz, 50% duty"));
    lv_obj_set_style_text_font(rangeLabel, lvgl_get_text_font(FONT_SIZE_SMALL), 0);

    lv_obj_t* movesLabel = lv_label_create(ctx->settingsMotorPanel);
    lv_label_set_text(movesLabel, tr("Revolutions"));
    lv_obj_t* movesRow = lv_obj_create(ctx->settingsMotorPanel);
    lv_obj_remove_style_all(movesRow);
    lv_obj_set_size(movesRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(movesRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(movesRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(movesRow, 4, 0);
    lv_obj_remove_flag(movesRow, LV_OBJ_FLAG_SCROLLABLE);
    ctx->motorRevolutionsInput = lv_textarea_create(movesRow);
    lv_obj_set_width(ctx->motorRevolutionsInput, 80);
    lv_textarea_set_one_line(ctx->motorRevolutionsInput, true);
    lv_textarea_set_accepted_chars(ctx->motorRevolutionsInput, "0123456789.");
    lv_textarea_set_max_length(ctx->motorRevolutionsInput, 12);
    lv_textarea_set_text(ctx->motorRevolutionsInput, "100");
    lv_obj_add_event_cb(ctx->motorRevolutionsInput, onNumericFieldFocused, LV_EVENT_FOCUSED, nullptr);
    ctx->motorDirectionDropdown = lv_dropdown_create(movesRow);
    std::string directionOptions = std::string(tr("Up")) + "\n" + tr("Down");
    lv_dropdown_set_options(ctx->motorDirectionDropdown, directionOptions.c_str());
    lv_dropdown_set_selected(ctx->motorDirectionDropdown, 0);
    lv_obj_set_width(ctx->motorDirectionDropdown, 120);
    makeButton(movesRow, tr("Move"), onMotorMove, ctx, 100);

    lv_obj_t* measuredLabel = lv_label_create(ctx->settingsMotorPanel);
    lv_label_set_text(measuredLabel, tr("Measured displacement"));
    lv_obj_t* measuredRow = lv_obj_create(ctx->settingsMotorPanel);
    lv_obj_remove_style_all(measuredRow);
    lv_obj_set_size(measuredRow, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(measuredRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(measuredRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(measuredRow, 4, 0);
    lv_obj_remove_flag(measuredRow, LV_OBJ_FLAG_SCROLLABLE);
    ctx->motorMeasuredInput = lv_textarea_create(measuredRow);
    lv_obj_set_width(ctx->motorMeasuredInput, 80);
    lv_textarea_set_one_line(ctx->motorMeasuredInput, true);
    lv_textarea_set_accepted_chars(ctx->motorMeasuredInput, "0123456789.");
    lv_textarea_set_max_length(ctx->motorMeasuredInput, 12);
    lv_obj_add_event_cb(ctx->motorMeasuredInput, onNumericFieldFocused, LV_EVENT_FOCUSED, nullptr);
    lv_obj_t* measuredUnit = lv_label_create(measuredRow);
    lv_label_set_text(measuredUnit, "mm");
    makeButton(measuredRow, tr("Calibrate"), onMotorCalibrate, ctx, 100);

    ctx->motorCalibrationLabel = lv_label_create(ctx->settingsMotorPanel);
    updateMotorCalibrationLabel(ctx);
    ctx->motorMessageLabel = lv_label_create(ctx->settingsMotorPanel);
    lv_label_set_text(ctx->motorMessageLabel, "");

    if (ctx->settingsTab != SettingsTab::Email && ctx->settingsTab != SettingsTab::LoadCell &&
        ctx->settingsTab != SettingsTab::Motor) {
        ctx->settingsTab = SettingsTab::Email;
    }
    lvgl_tabs_set_selected(ctx->settingsTabs, static_cast<uint32_t>(ctx->settingsTab));
    showSettingsTab(ctx);
}

/** One image button per .svg file of assets/btns_essays, laid out as a wrapping grid. */
void buildAssaySelection(Context* ctx) {
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lv_obj_t* subtitle = lv_label_create(ctx->content);
    lv_label_set_text(subtitle, tr("Choose the test"));

    if (ctx->essaySelectionButtons.empty()) {
        // No artwork: the two active tests are still reachable.
        makeButton(ctx->content, tr("Traction test"), onAssayTraction, ctx, LV_PCT(85));
        makeButton(ctx->content, tr("Flexion test"), onAssayFlexion, ctx, LV_PCT(85));
        return;
    }

    // The grid is measured against the room the content really has, not the display: the window can
    // be narrower than the screen (the OS reserves insets), and a grid sized from the display would
    // run off the right edge.
    lv_obj_update_layout(ctx->content);
    lv_coord_t available = lv_obj_get_content_width(ctx->content);
    if (available <= 0) available = lv_display_get_horizontal_resolution(nullptr) - 2 * SCREEN_MARGIN;
    const auto metrics = layout::essayGridForWidth(available);
    // 1.5x the original artwork only on this screen: both image and clickable tile grow.
    const lv_coord_t artWidth = (metrics.cellWidth - 2 * TILE_PAD) * 3 / 2;
    const lv_coord_t artHeight = ESSAY_SELECTION_ART_HEIGHT;

    lv_obj_t* grid = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(grid);
    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_flex_grow(grid, 1);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, TILE_GAP, 0);
    lv_obj_set_style_pad_column(grid, TILE_GAP, 0);
    lv_obj_set_style_pad_all(grid, 0, 0);

    for (const ImageButton& asset : ctx->essaySelectionButtons) {
        makeImageTile(grid, asset, asset.label.c_str(), artWidth, artHeight, onEssayButton, ctx);
    }
    LOG_I(TAG, "essay screen: %u buttons, %d columns, available %d, art box %dx%d, cell %dx%d",
          static_cast<unsigned>(ctx->essaySelectionButtons.size()), metrics.columns,
          static_cast<int>(available), static_cast<int>(artWidth), static_cast<int>(artHeight),
          static_cast<int>(metrics.cellWidth), static_cast<int>(metrics.cellHeight));
}

/** The test screen of an essay whose acquisition isn't implemented yet. */
void buildUnavailable(Context* ctx) {
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t* icon = lv_label_create(ctx->content);
    lv_label_set_text(icon, LV_SYMBOL_IMAGE);
    lv_obj_set_style_text_font(icon, lvgl_get_text_font(FONT_SIZE_LARGE), 0);

    ctx->unavailableLabel = lv_label_create(ctx->content);
    lv_label_set_text(ctx->unavailableLabel, tr("This test is not available yet"));
    lv_obj_set_style_text_align(ctx->unavailableLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(ctx->unavailableLabel, LV_PCT(80));
    lv_label_set_long_mode(ctx->unavailableLabel, LV_LABEL_LONG_MODE_WRAP);
}

/** True when the display is wider than it is tall (landscape). */
bool isLandscape() {
    return lv_display_get_horizontal_resolution(nullptr) > lv_display_get_vertical_resolution(nullptr);
}

/** Whether a field belongs to the left column (test control) rather than the right (specimen). */
bool isLeftField(ConfigFieldId id) {
    return id != ConfigFieldId::Shape && id != ConfigFieldId::DimA && id != ConfigFieldId::DimB &&
           id != ConfigFieldId::TestDirection;
}

/** Width (px) of a text at the given font, measured with a temporary label. */
lv_coord_t measureTextWidth(const char* text, const lv_font_t* font) {
    lv_obj_t* label = lv_label_create(lv_scr_act());
    lv_obj_set_style_text_font(label, font, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text(label, text);
    lv_obj_update_layout(label);
    const lv_coord_t w = lv_obj_get_width(label);
    lv_obj_delete(label);
    return w;
}

/** Width (px) of the widest translated text of a field: its label and every option. */
lv_coord_t fieldTextWidth(const ConfigField& field, const lv_font_t* font) {
    lv_coord_t maxW = measureTextWidth(tr(field.label), font);

    if (field.kind == ConfigFieldKind::Choice) {
        const std::string options = translatedOptions(field.options);
        std::string remaining = options;
        while (!remaining.empty()) {
            const size_t pos = remaining.find('\n');
            const std::string part = (pos == std::string::npos) ? remaining : remaining.substr(0, pos);
            const lv_coord_t w = measureTextWidth(part.c_str(), font);
            if (w > maxW) maxW = w;
            if (pos == std::string::npos) break;
            remaining.erase(0, pos + 1);
        }
    }
    return maxW;
}

/** Formats a number without trailing zeros ("12.7", "3", "600", "5"). */
void formatNumber(float value, char* buf, size_t size) {
    snprintf(buf, size, "%.3f", static_cast<double>(value));
    size_t len = strlen(buf);
    while (len > 0 && buf[len - 1] == '0') buf[--len] = '\0';
    if (len > 0 && buf[len - 1] == '.') buf[len - 1] = '\0';
}

/** Writes a config number back into its textarea (used when the stop method changes the value). */
void syncConfigNumberWidget(Context* ctx, uint8_t fieldIndex) {
    if (fieldIndex >= MAX_CONFIG_FIELDS || ctx->configFieldTextareas[fieldIndex] == nullptr) return;
    char buffer[16];
    formatNumber(ctx->configValues[fieldIndex].number, buffer, sizeof(buffer));
    lv_textarea_set_text(ctx->configFieldTextareas[fieldIndex], buffer);
}

/** Width of one column: the widest field text plus room for the dropdown arrow and padding. */
lv_coord_t columnWidth(const ConfigSchema& schema, bool left, const lv_font_t* font) {
    lv_coord_t maxW = 0;
    for (uint8_t i = 0; i < schema.count; i++) {
        if (isLeftField(schema.fields[i].id) != left) continue;
        const lv_coord_t w = fieldTextWidth(schema.fields[i], font);
        if (w > maxW) maxW = w;
    }
    return maxW + 48;
}

/** A flex column that holds the fields of one side, sized to its content. */
lv_obj_t* makeFieldColumn(lv_obj_t* parent, lv_coord_t width) {
    lv_obj_t* column = lv_obj_create(parent);
    lv_obj_remove_style_all(column);
    lv_obj_set_width(column, width);
    lv_obj_set_height(column, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(column, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(column, 8, 0);
    return column;
}

/** Adds one field (label above a dropdown) to a column. */
void addConfigField(Context* ctx, lv_obj_t* column, const ConfigSchema& schema, uint8_t index) {
    const ConfigField& field = schema.fields[index];

    lv_obj_t* block = lv_obj_create(column);
    lv_obj_remove_style_all(block);
    lv_obj_set_width(block, LV_PCT(100));
    lv_obj_set_height(block, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(block, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(block, 4, 0);
    ctx->configFieldRows[index] = block;

    lv_obj_t* label = lv_label_create(block);
    lv_label_set_text(label, tr(field.label));
    lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(label, LV_PCT(100));
    ctx->configFieldLabels[index] = label;

    if (field.kind == ConfigFieldKind::Choice) {
        lv_obj_t* dropdown = lv_dropdown_create(block);
        const std::string options = translatedOptions(field.options);
        lv_dropdown_set_options(dropdown, options.c_str());
        lv_dropdown_set_selected(dropdown, ctx->configValues[index].index);
        lv_obj_set_width(dropdown, LV_PCT(100));
        lv_obj_set_user_data(dropdown, reinterpret_cast<void*>(static_cast<uintptr_t>(index)));
        lv_obj_add_event_cb(dropdown, onConfigChanged, LV_EVENT_VALUE_CHANGED, ctx);
    } else {
        // Number: a one-line textarea that only accepts digits, dot and minus.
        lv_obj_t* row = lv_obj_create(block);
        lv_obj_remove_style_all(row);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 6, 0);

        lv_obj_t* textarea = lv_textarea_create(row);
        ctx->configFieldTextareas[index] = textarea;
        lv_textarea_set_one_line(textarea, true);
        lv_textarea_set_accepted_chars(textarea, "0123456789.-");
        lv_textarea_set_max_length(textarea, 12);
        char valueBuf[16];
        formatNumber(ctx->configValues[index].number, valueBuf, sizeof(valueBuf));
        lv_textarea_set_text(textarea, valueBuf);
        lv_obj_set_flex_grow(textarea, 1);
        lv_obj_set_user_data(textarea, reinterpret_cast<void*>(static_cast<uintptr_t>(index)));
        lv_obj_add_event_cb(textarea, onConfigNumberChanged, LV_EVENT_VALUE_CHANGED, ctx);
        lv_obj_add_event_cb(textarea, onNumericFieldFocused, LV_EVENT_FOCUSED, nullptr);

        lv_obj_t* unit = lv_label_create(row);
        lv_label_set_text(unit, field.unit);
        ctx->configUnitLabels[index] = unit;
    }
}

/** The essay artwork, at `scale`× its natural size. */
void addEssayImage(Context* ctx, lv_obj_t* parent, uint8_t scale) {
    if (ctx->selectedEssayAsset == nullptr || ctx->selectedEssayAsset->image.data == nullptr) return;
    const lv_image_dsc_t& dsc = ctx->selectedEssayAsset->image;
    lv_obj_t* image = lv_image_create(parent);
    lv_image_set_src(image, &dsc);
    lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(image, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_set_size(image, static_cast<lv_coord_t>(dsc.header.w) * scale,
                    static_cast<lv_coord_t>(dsc.header.h) * scale);
}

/** The configuration screen: the essay artwork centred, with the fields on both sides. */
void buildTestConfig(Context* ctx) {
    // Centre the image + side columns (and the area label) on the screen, in both orientations.
    lv_obj_set_flex_align(ctx->content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    const ConfigSchema schema = configSchemaFor(ctx->assay);
    ctx->configFieldCount = schema.count;
    const lv_font_t* font = lvgl_get_text_font(FONT_SIZE_DEFAULT);
    const lv_coord_t leftW = columnWidth(schema, true, font);
    const lv_coord_t rightW = columnWidth(schema, false, font);
    // The landscape has more room: show the artwork doubled there.
    const uint8_t imageScale = isLandscape() ? 2 : 1;

    // One centred row: left column | image | right column, with 10 px gaps.
    lv_obj_t* group = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(group);
    lv_obj_set_width(group, LV_SIZE_CONTENT);
    lv_obj_set_height(group, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(group, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(group, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(group, 10, 0);

    lv_obj_t* leftColumn = makeFieldColumn(group, leftW);
    addEssayImage(ctx, group, imageScale);
    lv_obj_t* rightColumn = makeFieldColumn(group, rightW);

    for (uint8_t i = 0; i < schema.count; i++) {
        addConfigField(ctx, isLeftField(schema.fields[i].id) ? leftColumn : rightColumn, schema, i);
    }

    ctx->configAreaLabel = lv_label_create(ctx->content);
    lv_obj_set_style_text_font(ctx->configAreaLabel, lvgl_get_text_font(FONT_SIZE_DEFAULT), 0);
    lv_obj_set_width(ctx->configAreaLabel, LV_PCT(100));
    lv_obj_set_style_text_align(ctx->configAreaLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_margin_top(ctx->configAreaLabel, 10, 0);
    updateConfigArea(ctx);
    updateDimFields(ctx);
}

void buildTest(Context* ctx) {
    if (ctx->assay == AssayType::Other) {
        buildUnavailable(ctx);
        return;
    }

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

    // Value row: the three readings in the large font, since the graph no longer fills the screen.
    lv_obj_t* valueRow = makeRow(ctx->content);
    lv_obj_set_flex_align(valueRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ctx->forceLabel = lv_label_create(valueRow);
    ctx->displacementLabel = lv_label_create(valueRow);
    ctx->timeLabel = lv_label_create(valueRow);
    lv_obj_set_style_text_font(ctx->forceLabel, lvgl_get_text_font(FONT_SIZE_LARGE), 0);
    lv_obj_set_style_text_font(ctx->displacementLabel, lvgl_get_text_font(FONT_SIZE_LARGE), 0);
    lv_obj_set_style_text_font(ctx->timeLabel, lvgl_get_text_font(FONT_SIZE_LARGE), 0);
    updateValueLabels(ctx);

    // Graph area: half of the height it used to take, so the readings and the controls breathe.
    // The axis titles are LVGL labels (translated and accented); the numeric scales are drawn
    // inside the canvas by Plot::render().
    lv_obj_t* graphBox = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(graphBox);
    lv_obj_set_width(graphBox, LV_PCT(100));
    lv_obj_set_height(graphBox, LV_PCT(45));
    lv_obj_remove_flag(graphBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(graphBox, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(graphBox, 0, 0);
    lv_obj_set_style_pad_row(graphBox, 2, 0);

    char axisText[64];
    snprintf(axisText, sizeof(axisText), "%s (N)", tr("Force"));
    lv_obj_t* forceAxis = lv_label_create(graphBox);
    lv_label_set_text(forceAxis, axisText);
    lv_obj_set_style_text_font(forceAxis, lvgl_get_text_font(FONT_SIZE_SMALL), 0);

    ctx->graphContainer = lv_obj_create(graphBox);
    lv_obj_remove_style_all(ctx->graphContainer);
    lv_obj_set_width(ctx->graphContainer, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->graphContainer, 1);
    lv_obj_remove_flag(ctx->graphContainer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(ctx->graphContainer, onGraphSizeChanged, LV_EVENT_SIZE_CHANGED, ctx);
    ctx->plot.attach(ctx->graphContainer,
                     lv_obj_get_content_width(ctx->graphContainer),
                     lv_obj_get_content_height(ctx->graphContainer));
    ctx->plot.beginData(plotRangeFor(ctx->assay));

    snprintf(axisText, sizeof(axisText), "%s (mm)", tr("Displacement"));
    lv_obj_t* displacementAxis = lv_label_create(graphBox);
    lv_label_set_text(displacementAxis, axisText);
    lv_obj_set_style_text_font(displacementAxis, lvgl_get_text_font(FONT_SIZE_SMALL), 0);
    lv_obj_set_width(displacementAxis, LV_PCT(100));
    lv_obj_set_style_text_align(displacementAxis, LV_TEXT_ALIGN_CENTER, 0);

    // Manual motor controls under the graph, centred. Up/Down are disabled while the test runs.
    buildMotorControlsRow(ctx, ctx->content, &ctx->testMotorUpButton, &ctx->testMotorDownButton);

    // Spacer: keeps the status/start row at the bottom of the screen.
    lv_obj_t* spacer = lv_obj_create(ctx->content);
    lv_obj_remove_style_all(spacer);
    lv_obj_set_width(spacer, LV_PCT(100));
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_remove_flag(spacer, LV_OBJ_FLAG_SCROLLABLE);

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
    ctx->testMotorUpButton = nullptr;
    ctx->testMotorDownButton = nullptr;
    ctx->rateDropdown = nullptr;
    ctx->emailInput = nullptr;
    ctx->emailErrorLabel = nullptr;
    ctx->secretInput = nullptr;
    ctx->secretStatusLabel = nullptr;
    ctx->settingsTabs = nullptr;
    ctx->settingsEmailPanel = nullptr;
    ctx->settingsCellPanel = nullptr;
    ctx->settingsMotorPanel = nullptr;
    ctx->motorStatusLabel = nullptr;
    ctx->motorFrequencyInput = nullptr;
    ctx->motorPulsesInput = nullptr;
    ctx->motorRpmLabel = nullptr;
    ctx->motorRevolutionsInput = nullptr;
    ctx->motorDirectionDropdown = nullptr;
    ctx->motorMeasuredInput = nullptr;
    ctx->motorCalibrationLabel = nullptr;
    ctx->motorMessageLabel = nullptr;
    ctx->cellDropdown = nullptr;
    ctx->cellCapacityInput = nullptr;
    ctx->cellSensitivityInput = nullptr;
    ctx->cellMaxTimeInput = nullptr;
    ctx->cellStatusLabel = nullptr;
    ctx->unavailableLabel = nullptr;
    ctx->configAreaLabel = nullptr;
    for (uint8_t i = 0; i < MAX_CONFIG_FIELDS; i++) {
        ctx->configFieldLabels[i] = nullptr;
        ctx->configFieldRows[i] = nullptr;
        ctx->configUnitLabels[i] = nullptr;
        ctx->configFieldTextareas[i] = nullptr;
    }

    // Toolbar: title and navigation action depend on the current view.
    switch (ctx->view) {
        case View::ModeSelection:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Load Cell"));
            lvgl_toolbar_add_text_button_action(ctx->toolbar, LV_SYMBOL_SETTINGS, onOpenSettings, ctx);
            break;
        case View::Email:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Student email"));
            lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBack, ctx);
            break;
        case View::AssaySelection:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Choose the test"));
            lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBack, ctx);
            break;
        case View::Test:
            ctx->toolbar = lvgl_toolbar_create(ctx->root,
                                               ctx->selectedEssay.empty() ? tr("Load Cell") : ctx->selectedEssay.c_str());
            lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBack, ctx);
            lvgl_toolbar_add_text_button_action(ctx->toolbar, LV_SYMBOL_SETTINGS, onSettings, ctx);
            break;
        case View::TestConfig:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Configure"));
            lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBack, ctx);
            break;
        case View::Settings:
            ctx->toolbar = lvgl_toolbar_create(ctx->root, tr("Configure"));
            lvgl_toolbar_set_nav_action(ctx->toolbar, LV_SYMBOL_LEFT, onBack, ctx);
            break;
    }

    ctx->content = lv_obj_create(ctx->root);
    lv_obj_remove_style_all(ctx->content);
    lv_obj_set_width(ctx->content, LV_PCT(100));
    lv_obj_set_flex_grow(ctx->content, 1);
    lv_obj_set_flex_flow(ctx->content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(ctx->content, SCREEN_MARGIN, 0);
    lv_obj_set_style_pad_row(ctx->content, 4, 0);
    lv_obj_remove_flag(ctx->content, LV_OBJ_FLAG_SCROLLABLE);

    switch (ctx->view) {
        case View::ModeSelection: buildModeSelection(ctx); break;
        case View::Email: buildEmail(ctx); break;
        case View::AssaySelection: buildAssaySelection(ctx); break;
        case View::Test: buildTest(ctx); break;
        case View::TestConfig: buildTestConfig(ctx); break;
        case View::Settings: buildSettings(ctx); break;
    }

    lv_obj_update_layout(ctx->root);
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
    ctx->motor.stop();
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
    ctx->testMotorUpButton = nullptr;
    ctx->testMotorDownButton = nullptr;
    ctx->rateDropdown = nullptr;
    ctx->emailInput = nullptr;
    ctx->emailErrorLabel = nullptr;
    ctx->secretInput = nullptr;
    ctx->secretStatusLabel = nullptr;
    ctx->settingsTabs = nullptr;
    ctx->settingsEmailPanel = nullptr;
    ctx->settingsCellPanel = nullptr;
    ctx->settingsMotorPanel = nullptr;
    ctx->motorStatusLabel = nullptr;
    ctx->motorFrequencyInput = nullptr;
    ctx->motorPulsesInput = nullptr;
    ctx->motorRpmLabel = nullptr;
    ctx->motorRevolutionsInput = nullptr;
    ctx->motorDirectionDropdown = nullptr;
    ctx->motorMeasuredInput = nullptr;
    ctx->motorCalibrationLabel = nullptr;
    ctx->motorMessageLabel = nullptr;
    ctx->cellDropdown = nullptr;
    ctx->cellCapacityInput = nullptr;
    ctx->cellSensitivityInput = nullptr;
    ctx->cellMaxTimeInput = nullptr;
    ctx->cellStatusLabel = nullptr;
    ctx->unavailableLabel = nullptr;
    ctx->configAreaLabel = nullptr;
    for (uint8_t i = 0; i < MAX_CONFIG_FIELDS; i++) {
        ctx->configFieldLabels[i] = nullptr;
        ctx->configFieldRows[i] = nullptr;
        ctx->configUnitLabels[i] = nullptr;
        ctx->configFieldTextareas[i] = nullptr;
    }

    // The artwork is owned by the app, not by the window: it stays loaded when the window is
    // re-created (e.g. after switching apps) and is released by main() when the app exits.
}

} // namespace celulacarga
