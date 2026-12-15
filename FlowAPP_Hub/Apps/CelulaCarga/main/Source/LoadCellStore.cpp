#include "LoadCellStore.h"

#include "Types.h"

#include <app/paths.h>
#include <tactility/file_ops.h>
#include <tactility/log.h>
#include <tactility/preferences.h>

#include <cstdio>

namespace celulacarga {

namespace {

constexpr auto* TAG = "CelulaCarga";

constexpr const char* LOAD_CELL_PROPERTIES_FILE = "cell.properties";
constexpr const char* KEY_COUNT = "count";
constexpr const char* KEY_SELECTED = "selected";
constexpr const char* KEY_MAX_TEST_TIME_SEC = "max_test_time_s";

/** Fixed hardware/electrical values used by the conversion equation. */
constexpr float EXCITATION_V = 5.0f;
constexpr float REFERENCE_V = 5.0f;
constexpr float PGA_GAIN = 128.0f;
constexpr float ADC_FULL_SCALE_CODES = 8388608.0f; // 2^23
constexpr float GRAVITY = 9.80665f;

constexpr size_t PATH_BUFFER_SIZE = 192;

struct SaveCellProfilesJob {
    LoadCellProfile profiles[MAX_LOAD_CELL_PROFILES];
    uint8_t count = 0;
    uint8_t selected = 0;
};

struct SaveMaxTestTimeJob {
    float seconds = DEFAULT_MAX_TEST_TIME_SEC;
};

void capacityKey(char* out, size_t size, uint8_t index) {
    snprintf(out, size, "cell%u_capacity_g", static_cast<unsigned>(index));
}

void sensitivityKey(char* out, size_t size, uint8_t index) {
    snprintf(out, size, "cell%u_sensitivity_mv_x1000", static_cast<unsigned>(index));
}

void saveCellProfilesJob(void* argument) {
    auto* job = static_cast<SaveCellProfilesJob*>(argument);

    char path[PATH_BUFFER_SIZE];
    if (app_paths_get_user_data_path(APP_ID, LOAD_CELL_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        LOG_W(TAG, "cell: could not resolve settings path");
        delete job;
        return;
    }

    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) {
        LOG_W(TAG, "cell: could not open settings");
        delete job;
        return;
    }

    preferences_put_int32(preferences, KEY_COUNT, static_cast<int32_t>(job->count));
    preferences_put_int32(preferences, KEY_SELECTED, static_cast<int32_t>(job->selected));
    for (uint8_t i = 0; i < job->count && i < MAX_LOAD_CELL_PROFILES; i++) {
        char key[40];
        capacityKey(key, sizeof(key), i);
        preferences_put_int32(preferences, key,
                              static_cast<int32_t>(job->profiles[i].capacityKg * 1000.0f + 0.5f));
        sensitivityKey(key, sizeof(key), i);
        preferences_put_int32(preferences, key,
                              static_cast<int32_t>(job->profiles[i].sensitivityMvPerV * 1000.0f + 0.5f));
    }
    preferences_close(preferences);
    delete job;
}

void saveMaxTestTimeJob(void* argument) {
    auto* job = static_cast<SaveMaxTestTimeJob*>(argument);

    char path[PATH_BUFFER_SIZE];
    if (app_paths_get_user_data_path(APP_ID, LOAD_CELL_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        LOG_W(TAG, "cell: could not resolve settings path");
        delete job;
        return;
    }

    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) {
        LOG_W(TAG, "cell: could not open settings");
        delete job;
        return;
    }

    preferences_put_int32(preferences, KEY_MAX_TEST_TIME_SEC,
                          static_cast<int32_t>(job->seconds + 0.5f));
    preferences_close(preferences);
    delete job;
}

} // namespace

void loadCellProfiles(LoadCellProfile* profiles, uint8_t& count, uint8_t& selected) {
    if (profiles == nullptr) {
        count = 0;
        selected = 0;
        return;
    }

    profiles[0] = LoadCellProfile{};
    count = 1;
    selected = 0;

    char path[PATH_BUFFER_SIZE];
    if (app_paths_get_user_data_path(APP_ID, LOAD_CELL_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        return;
    }

    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) return;

    int32_t storedCount = 0;
    int32_t storedSelected = 0;
    const bool hasCount = preferences_opt_int32(preferences, KEY_COUNT, &storedCount);
    const bool hasSelected = preferences_opt_int32(preferences, KEY_SELECTED, &storedSelected);

    LoadCellProfile loaded[MAX_LOAD_CELL_PROFILES];
    uint8_t loadedCount = 0;
    if (hasCount) {
        if (storedCount < 0) storedCount = 0;
        if (storedCount > static_cast<int32_t>(MAX_LOAD_CELL_PROFILES)) {
            storedCount = static_cast<int32_t>(MAX_LOAD_CELL_PROFILES);
        }
        for (uint8_t i = 0; i < static_cast<uint8_t>(storedCount); i++) {
            char key[40];
            int32_t capacityG = 0;
            int32_t sensitivityMilli = 0;
            capacityKey(key, sizeof(key), i);
            const bool hasCapacity = preferences_opt_int32(preferences, key, &capacityG);
            sensitivityKey(key, sizeof(key), i);
            const bool hasSensitivity = preferences_opt_int32(preferences, key, &sensitivityMilli);
            if (!hasCapacity || !hasSensitivity || capacityG <= 0 || sensitivityMilli <= 0) continue;
            loaded[loadedCount].capacityKg = static_cast<float>(capacityG) / 1000.0f;
            loaded[loadedCount].sensitivityMvPerV = static_cast<float>(sensitivityMilli) / 1000.0f;
            loadedCount++;
        }
    }
    preferences_close(preferences);

    if (loadedCount == 0) {
        // Missing/invalid file: keep the default profile from the top of this function.
        return;
    }
    for (uint8_t i = 0; i < loadedCount; i++) {
        profiles[i] = loaded[i];
    }
    count = loadedCount;
    if (hasSelected && storedSelected < static_cast<int32_t>(count)) {
        selected = static_cast<uint8_t>(storedSelected < 0 ? 0 : storedSelected);
    }
}

bool saveCellProfiles(const LoadCellProfile* profiles, uint8_t count, uint8_t selected) {
    if (profiles == nullptr || count == 0) return false;
    if (count > MAX_LOAD_CELL_PROFILES) count = MAX_LOAD_CELL_PROFILES;
    if (selected >= count) selected = static_cast<uint8_t>(count - 1);

    auto* job = new SaveCellProfilesJob;
    if (job == nullptr) return false;
    for (uint8_t i = 0; i < count; i++) {
        job->profiles[i] = profiles[i];
    }
    job->count = count;
    job->selected = selected;

    if (file_ops_queue(saveCellProfilesJob, job, nullptr) != ERROR_NONE) {
        LOG_E(TAG, "cell: failed to queue settings save");
        delete job;
        return false;
    }
    return true;
}

float loadCellForceNPerCount(const LoadCellProfile& profile) {
    if (profile.capacityKg <= 0.0f || profile.sensitivityMvPerV <= 0.0f) return 0.0f;

    const float outputV = (profile.sensitivityMvPerV / 1000.0f) * EXCITATION_V;
    const float codesAtCapacity = outputV * PGA_GAIN / REFERENCE_V * ADC_FULL_SCALE_CODES;
    if (codesAtCapacity <= 0.0f) return 0.0f;
    return profile.capacityKg * GRAVITY / codesAtCapacity;
}

float loadMaxTestTimeSec() {
    char path[PATH_BUFFER_SIZE];
    if (app_paths_get_user_data_path(APP_ID, LOAD_CELL_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        return DEFAULT_MAX_TEST_TIME_SEC;
    }

    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) return DEFAULT_MAX_TEST_TIME_SEC;

    int32_t storedSeconds = 0;
    const bool hasValue = preferences_opt_int32(preferences, KEY_MAX_TEST_TIME_SEC, &storedSeconds);
    preferences_close(preferences);
    if (!hasValue) return DEFAULT_MAX_TEST_TIME_SEC;

    float seconds = static_cast<float>(storedSeconds);
    if (seconds < MIN_MAX_TEST_TIME_SEC) seconds = MIN_MAX_TEST_TIME_SEC;
    if (seconds > MAX_MAX_TEST_TIME_SEC) seconds = MAX_MAX_TEST_TIME_SEC;
    return seconds;
}

bool saveMaxTestTimeSec(float seconds) {
    if (seconds < MIN_MAX_TEST_TIME_SEC) seconds = MIN_MAX_TEST_TIME_SEC;
    if (seconds > MAX_MAX_TEST_TIME_SEC) seconds = MAX_MAX_TEST_TIME_SEC;

    auto* job = new SaveMaxTestTimeJob;
    if (job == nullptr) return false;
    job->seconds = seconds;

    if (file_ops_queue(saveMaxTestTimeJob, job, nullptr) != ERROR_NONE) {
        LOG_E(TAG, "cell: failed to queue max test time save");
        delete job;
        return false;
    }
    return true;
}

} // namespace celulacarga
