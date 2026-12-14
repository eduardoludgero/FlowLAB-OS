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

/** How long one simulated test runs: it stops by itself after this many seconds. */
constexpr float RUN_DURATION_SEC = 5.0f;

/** Access level. The student has limited features; the teacher has full control. */
enum class AccessMode : uint8_t {
    Student,
    Teacher,
};

/** Tabs of the settings screen (the gear button on the mode-selection screen). */
enum class SettingsTab : uint8_t {
    Email = 0,
    LoadCell = 1,
    Motor = 2,
};

/**
 * The mechanical test being run: one per artwork in assets/btns_essays. `Other` covers a file that
 * the app doesn't recognise yet (it still becomes a button, but there is no curve for it).
 */
enum class AssayType : uint8_t {
    Adhesion,     // Ensaio de Aderência
    PullOut,      // Ensaio de Arrancamento
    Friction,     // Ensaio de Atrito
    Shear,        // Ensaio de Cisalhamento
    Compression,  // Ensaio de Compressão
    Peel,         // Ensaio de Descolamento
    Bending,      // Ensaio de Dobramento
    DeepDrawing,  // Ensaio de Embutimento
    Crushing,     // Ensaio de Esmagamento
    Fatigue,      // Ensaio de Fadiga
    Flexure,      // Ensaio de Flexão
    Traction,     // Ensaio de Tração
    Other,
};

/** The current screen of the app. */
enum class View : uint8_t {
    ModeSelection,   // choose student / teacher
    Email,           // student email input (student mode only)
    AssaySelection,  // choose traction / flexion
    Test,            // the assay screen (chart + start button)
    TestConfig,      // the configuration of the current assay (gear button)
    Settings,        // app settings (email relay secret)
};

/** One measured sample. */
struct Sample {
    float timeSec = 0.0f;
    float forceN = 0.0f;
    float displacementMm = 0.0f;
};

} // namespace celulacarga
