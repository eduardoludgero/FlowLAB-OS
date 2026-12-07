#pragma once

#include "Types.h"

#include <cstdint>

namespace celulacarga {

/** Maximum number of configurable fields across all assays. */
constexpr uint8_t MAX_CONFIG_FIELDS = 8;

/**
 * Stable id of a configurable field. The app reads values back by id, so the ids are independent of
 * the display order and of how many fields a given assay declares.
 */
enum class ConfigFieldId : uint8_t {
    StopMode,      // how the test finishes: time / force / displacement
    StopValue,     // the target of StopMode (s, N or mm)
    Shape,         // specimen cross-section: circular / square / rectangular
    DimA,          // diameter (circular), side (square) or width (rectangular), in mm
    DimB,          // thickness, in mm (rectangular only)
    Cycles,        // fatigue: number of load cycles
    Span,          // flexure/bending: distance between the supports, in mm
    NormalLoad,    // friction: normal force, in N
};

/**
 * One configurable field, rendered as a dropdown. `values` is a parallel array of numeric values for
 * the numeric fields (so the selected index maps to a number without parsing strings); it is nullptr
 * for pure-choice fields (the index is the value).
 */
struct ConfigField {
    ConfigFieldId id;
    const char* label;    // msgid (English) for tr()
    const char* options;  // '\n'-separated options for lv_dropdown_set_options()
    const float* values;  // parallel numeric values, or nullptr for choice-only fields
    uint8_t defaultIndex;
    uint8_t count;
};

/** The fields of one assay, in display order. */
struct ConfigSchema {
    const ConfigField* fields;
    uint8_t count;
};

/** Runtime value of one field: the selected option index. */
struct ConfigValue {
    uint8_t index = 0;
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

} // namespace celulacarga
