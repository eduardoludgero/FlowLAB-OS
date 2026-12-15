#pragma once

#include <cstdint>

namespace celulacarga {

/** Maximum number of load-cell profiles the app can keep registered. */
constexpr uint8_t MAX_LOAD_CELL_PROFILES = 8;

/** First profile created when the user has not registered any cell yet. */
constexpr float DEFAULT_LOAD_CELL_CAPACITY_KG = 1000.0f;
constexpr float DEFAULT_LOAD_CELL_SENSITIVITY_MV_PER_V = 2.0f;

/** Safety limit for a real test, in seconds (the UI edits it in minutes). */
constexpr float DEFAULT_MAX_TEST_TIME_SEC = 600.0f;
constexpr float MIN_MAX_TEST_TIME_SEC = 1.0f;
constexpr float MAX_MAX_TEST_TIME_SEC = 86400.0f;

/** A registered load cell: rated capacity and sensitivity (excitation is fixed at 5 V). */
struct LoadCellProfile {
    float capacityKg = DEFAULT_LOAD_CELL_CAPACITY_KG;
    float sensitivityMvPerV = DEFAULT_LOAD_CELL_SENSITIVITY_MV_PER_V;
};

/**
 * Loads the registered cells and the selected index from `cell.properties`.
 * When the file is missing or invalid it leaves one default profile (1 t / 2 mV/V) selected.
 */
void loadCellProfiles(LoadCellProfile* profiles, uint8_t& count, uint8_t& selected);

/**
 * Queues the profiles and selected index to be written to flash by the file-ops task.
 * The values are copied, so the caller may reuse its array immediately.
 */
bool saveCellProfiles(const LoadCellProfile* profiles, uint8_t count, uint8_t selected);

/**
 * Converts the ADC full-scale reading to newtons for a profile.
 *
 * Excitation and reference are both 5 V (the universal supply mentioned by the user), the PGA
 * gain is 128 and the ADS1261 full scale is ±2^23 codes. The bridge output at rated capacity is
 * `sensitivity (mV/V) * excitation`, so:
 *   codes_at_capacity = outputV * gain / referenceV * 2^23
 *   N_per_count       = capacityKg * g / codes_at_capacity
 */
float loadCellForceNPerCount(const LoadCellProfile& profile);

/** Loads the maximum test time from `cell.properties` (defaults to 10 minutes). */
float loadMaxTestTimeSec();

/** Queues the maximum test time (seconds) to be written by the file-ops task. */
bool saveMaxTestTimeSec(float seconds);

} // namespace celulacarga
