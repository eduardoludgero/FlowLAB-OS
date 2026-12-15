#pragma once

#include "Types.h"

#include <cstdint>

namespace celulacarga {

/** Maximum number of configurable fields across all assays. */
constexpr uint8_t MAX_CONFIG_FIELDS = 10;

/** How the test ends; the index is what the StopMode choice stores. */
enum class StopMethod : uint8_t {
    Time = 0,          // elapsed seconds
    Force = 1,         // absolute force target (N)
    Displacement = 2,  // absolute displacement target (mm)
    Rupture = 3,       // sustained force drop from the peak
};

/** Number of options of the StopMode combobox. */
constexpr uint8_t STOP_METHOD_COUNT = 4;

/**
 * Stable id of a configurable field. The app reads values back by id, so the ids are independent of
 * the display order and of how many fields a given assay declares.
 */
enum class ConfigFieldId : uint8_t {
    StopMode,      // how the test finishes: time / force / displacement / rupture
    StopValue,     // the target of StopMode (s, N, mm) or the rupture drop (%)
    Shape,         // specimen cross-section: circular / square / rectangular
    DimA,          // diameter (circular), side (square) or width (rectangular), in mm
    DimB,          // thickness, in mm (rectangular only)
    Cycles,        // fatigue: number of load cycles
    Span,          // flexure/bending: distance between the supports, in mm
    NormalLoad,    // friction: normal force, in N
    RuptureConfirm,  // rupture: time the force must stay dropped, in ms
    RuptureMinForce, // rupture: minimum peak force that enables detection, in N
    GaugeLength,     // initial specimen length used by the traction strain equation, in mm
    TestDirection,   // motor direction used when the test starts: Up / Down
};

/** How a field is rendered and stored. */
enum class ConfigFieldKind : uint8_t {
    Choice,  // dropdown: the user picks one option (stored as an index)
    Number,  // numeric textarea: the user types a value (stored as a float)
};

/** One configurable field of an assay. */
struct ConfigField {
    ConfigFieldId id;
    ConfigFieldKind kind;
    const char* label;    // msgid (English) for tr()
    // Choice:
    const char* options;  // '\n'-separated options for lv_dropdown_set_options()
    uint8_t defaultIndex;
    // Number:
    float min;
    float max;
    float defaultValue;
    const char* unit;     // display unit, "" when unitless
};

/** The fields of one assay, in display order. */
struct ConfigSchema {
    const ConfigField* fields;
    uint8_t count;
};

/** Runtime value of one field. */
struct ConfigValue {
    uint8_t index = 0;    // Choice: selected option
    float number = 0.0f;  // Number: typed value
};

/** @return the schema of an assay (empty for `Other`). */
ConfigSchema configSchemaFor(AssayType assay);

/** Fills `out` (at least MAX_CONFIG_FIELDS entries) with the defaults of the assay's schema. */
void configDefaultsFor(AssayType assay, ConfigValue* out);

/** @return the index of a field in the schema, or -1 when the assay has no such field. */
int configFieldIndex(const ConfigSchema& schema, ConfigFieldId id);

/** @return the selected index of a choice field (default 0 when absent). */
uint8_t configChoice(const ConfigSchema& schema, const ConfigValue* values, ConfigFieldId id);

/** @return the numeric value of a field (default 0 when absent). */
float configNumber(const ConfigSchema& schema, const ConfigValue* values, ConfigFieldId id);

/** @return the cross-section area (mm²) from the shape and dimensions. */
float specimenArea(const ConfigSchema& schema, const ConfigValue* values);

/** @return the stop method selected in the StopMode field (Time when absent/unknown). */
StopMethod stopMethodFromIndex(uint8_t index);

/** @return the initial StopValue for a stop method (s, N, mm or %). */
float stopMethodDefaultValue(StopMethod method);

} // namespace celulacarga
