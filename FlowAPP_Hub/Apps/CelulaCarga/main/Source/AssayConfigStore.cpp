#include "AssayConfigStore.h"

#include "Types.h"

#include <app/paths.h>
#include <tactility/file_ops.h>
#include <tactility/log.h>
#include <tactility/preferences.h>

#include <cstdio>

namespace celulacarga {

namespace {

constexpr auto* TAG = "CelulaCarga";

constexpr const char* ASSAY_PROPERTIES_FILE = "assay.properties";
constexpr size_t PATH_BUFFER_SIZE = 192;

/** Numeric config values are stored as thousandths, matching the 3 decimals shown by the UI. */
constexpr float NUMBER_SCALE = 1000.0f;

struct SaveAssayConfigJob {
    AssayType assay = AssayType::Traction;
    ConfigValue values[MAX_CONFIG_FIELDS];
    float stopMethodValues[STOP_METHOD_COUNT];
};

void fieldKey(char* out, size_t size, AssayType assay, ConfigFieldId field, char kind) {
    snprintf(out, size, "a%u_f%u_%c", static_cast<unsigned>(assay), static_cast<unsigned>(field), kind);
}

void stopValueKey(char* out, size_t size, AssayType assay, uint8_t method) {
    snprintf(out, size, "a%u_sm%u", static_cast<unsigned>(assay), static_cast<unsigned>(method));
}

uint8_t countOptions(const char* options) {
    if (options == nullptr || options[0] == '\0') return 0;
    uint8_t count = 1;
    for (const char* p = options; *p != '\0'; p++) {
        if (*p == '\n') count++;
    }
    return count;
}

/** Writes all fields of an assay; the schema comes from the compilation unit, not from disk. */
void saveAssayConfigJob(void* argument) {
    auto* job = static_cast<SaveAssayConfigJob*>(argument);

    char path[PATH_BUFFER_SIZE];
    if (app_paths_get_user_data_path(APP_ID, ASSAY_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        LOG_W(TAG, "assay: could not resolve settings path");
        delete job;
        return;
    }

    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) {
        LOG_W(TAG, "assay: could not open settings");
        delete job;
        return;
    }

    const ConfigSchema schema = configSchemaFor(job->assay);
    for (uint8_t i = 0; i < schema.count; i++) {
        const ConfigField& field = schema.fields[i];
        char key[40];
        if (field.kind == ConfigFieldKind::Choice) {
            fieldKey(key, sizeof(key), job->assay, field.id, 'i');
            preferences_put_int32(preferences, key, static_cast<int32_t>(job->values[i].index));
        } else {
            fieldKey(key, sizeof(key), job->assay, field.id, 'n');
            preferences_put_int32(preferences, key,
                                  static_cast<int32_t>(job->values[i].number * NUMBER_SCALE + 0.5f));
        }
    }

    // Also keep the last value typed for each stop method, including methods not currently selected.
    for (uint8_t method = 0; method < STOP_METHOD_COUNT; method++) {
        char key[40];
        stopValueKey(key, sizeof(key), job->assay, method);
        preferences_put_int32(preferences, key,
                              static_cast<int32_t>(job->stopMethodValues[method] * NUMBER_SCALE + 0.5f));
    }
    preferences_close(preferences);
    delete job;
}

} // namespace

void loadAssayConfig(AssayType assay, const ConfigSchema& schema, ConfigValue* values,
                     float* stopMethodValues) {
    if (values == nullptr) return;

    char path[PATH_BUFFER_SIZE];
    if (app_paths_get_user_data_path(APP_ID, ASSAY_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        return;
    }

    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) return;

    for (uint8_t i = 0; i < schema.count; i++) {
        const ConfigField& field = schema.fields[i];
        char key[40];
        int32_t stored = 0;
        if (field.kind == ConfigFieldKind::Choice) {
            fieldKey(key, sizeof(key), assay, field.id, 'i');
            if (preferences_opt_int32(preferences, key, &stored)) {
                const uint8_t optionCount = countOptions(field.options);
                if (stored >= 0 && stored < optionCount) {
                    values[i].index = static_cast<uint8_t>(stored);
                }
            }
        } else {
            fieldKey(key, sizeof(key), assay, field.id, 'n');
            if (preferences_opt_int32(preferences, key, &stored)) {
                const float value = static_cast<float>(stored) / NUMBER_SCALE;
                if (value >= field.min && value <= field.max) {
                    values[i].number = value;
                }
            }
        }
    }

    if (stopMethodValues != nullptr) {
        for (uint8_t method = 0; method < STOP_METHOD_COUNT; method++) {
            char key[40];
            stopValueKey(key, sizeof(key), assay, method);
            int32_t stored = 0;
            if (!preferences_opt_int32(preferences, key, &stored) || stored <= 0) continue;
            const float value = static_cast<float>(stored) / NUMBER_SCALE;
            if (method == static_cast<uint8_t>(StopMethod::Rupture)) {
                if (value >= 1.0f && value <= 95.0f) stopMethodValues[method] = value;
            } else if (value >= 0.1f && value <= 5000.0f) {
                stopMethodValues[method] = value;
            }
        }
    }

    preferences_close(preferences);
}

bool saveAssayConfig(AssayType assay, const ConfigSchema& schema, const ConfigValue* values,
                     const float* stopMethodValues) {
    if (values == nullptr || schema.count == 0) return false;

    auto* job = new SaveAssayConfigJob;
    if (job == nullptr) return false;
    job->assay = assay;
    for (uint8_t i = 0; i < schema.count && i < MAX_CONFIG_FIELDS; i++) {
        job->values[i] = values[i];
    }
    for (uint8_t i = 0; i < STOP_METHOD_COUNT; i++) {
        job->stopMethodValues[i] = stopMethodValues != nullptr ? stopMethodValues[i] : 0.0f;
    }

    if (file_ops_queue(saveAssayConfigJob, job, nullptr) != ERROR_NONE) {
        LOG_E(TAG, "assay: failed to queue settings save");
        delete job;
        return false;
    }
    return true;
}

} // namespace celulacarga
