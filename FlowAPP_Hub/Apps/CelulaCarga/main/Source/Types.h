#pragma once

#include <cstddef>
#include <cstdint>

namespace celulacarga {

/** Must match manifest.properties' id */
constexpr const char* APP_ID = "flowlab.celulacarga";

/** Full scale used for the simulated load cell (and the plot's fixed X range). */
constexpr float FULL_SCALE_FORCE_N = 2000.0f;
/** Full scale used for the simulated displacement (and the plot's fixed Y range). */
constexpr float FULL_SCALE_DISPLACEMENT_MM = 40.0f;

/** Access level. The student has limited features; the teacher has full control. */
enum class AccessMode : uint8_t {
    Student,
    Teacher,
};

/** The mechanical test being run. `Other` covers the essays that the app can already show as a
 *  button but doesn't acquire data for yet (see the assets/btns_essays folder). */
enum class AssayType : uint8_t {
    Traction,
    Compression,
    Other,
};

/** The current screen of the app. */
enum class View : uint8_t {
    ModeSelection,   // choose student / teacher
    Email,           // student email input (student mode only)
    AssaySelection,  // choose traction / compression
    Test,            // the assay screen (chart + start button)
};

/** One measured sample. */
struct Sample {
    float timeSec = 0.0f;
    float forceN = 0.0f;
    float displacementMm = 0.0f;
};

} // namespace celulacarga
