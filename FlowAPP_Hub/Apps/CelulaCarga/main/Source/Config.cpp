#include "Config.h"

namespace celulacarga {

namespace {

constexpr ConfigField F_STOP_MODE = {
    ConfigFieldId::StopMode, ConfigFieldKind::Choice, "Stop criterion",
    "Time\nForce\nDisplacement\nRupture", 0, 0.0f, 0.0f, 0.0f, "",
};
constexpr ConfigField F_STOP_VALUE = {
    ConfigFieldId::StopValue, ConfigFieldKind::Number, "Criterion value",
    nullptr, 0, 0.1f, 5000.0f, 5.0f, "",
};
constexpr ConfigField F_SHAPE = {
    ConfigFieldId::Shape, ConfigFieldKind::Choice, "Specimen shape",
    "Circular\nSquare\nRectangular", 0, 0.0f, 0.0f, 0.0f, "",
};
constexpr ConfigField F_DIM_A = {
    ConfigFieldId::DimA, ConfigFieldKind::Number, "Width",
    nullptr, 0, 0.1f, 1000.0f, 12.7f, "mm",
};
constexpr ConfigField F_DIM_B = {
    ConfigFieldId::DimB, ConfigFieldKind::Number, "Thickness",
    nullptr, 0, 0.1f, 1000.0f, 3.0f, "mm",
};
constexpr ConfigField F_CYCLES = {
    ConfigFieldId::Cycles, ConfigFieldKind::Number, "Cycles",
    nullptr, 0, 1.0f, 1000000.0f, 600.0f, "",
};
constexpr ConfigField F_SPAN = {
    ConfigFieldId::Span, ConfigFieldKind::Number, "Span",
    nullptr, 0, 1.0f, 1000.0f, 96.0f, "mm",
};
constexpr ConfigField F_NORMAL_LOAD = {
    ConfigFieldId::NormalLoad, ConfigFieldKind::Number, "Normal load",
    nullptr, 0, 0.1f, 5000.0f, 50.0f, "N",
};
constexpr ConfigField F_RUPTURE_CONFIRM = {
    ConfigFieldId::RuptureConfirm, ConfigFieldKind::Number, "Confirmation time",
    nullptr, 0, 0.0f, 5000.0f, 150.0f, "ms",
};
constexpr ConfigField F_RUPTURE_MIN_FORCE = {
    ConfigFieldId::RuptureMinForce, ConfigFieldKind::Number, "Minimum peak force",
    nullptr, 0, 0.0f, 5000.0f, 50.0f, "N",
};
constexpr ConfigField F_GAUGE_LENGTH = {
    ConfigFieldId::GaugeLength, ConfigFieldKind::Number, "Gauge length",
    nullptr, 0, 0.1f, 1000.0f, 50.0f, "mm",
};
constexpr ConfigField F_TEST_DIRECTION = {
    ConfigFieldId::TestDirection, ConfigFieldKind::Choice, "Motor direction",
    "Up\nDown", 0, 0.0f, 0.0f, 0.0f, "",
};

// Field lists per assay. Most assays share the same fields; the ones below add the field that
// only their test method needs. The two rupture fields stay hidden until the Rupture stop method
// is selected.
const ConfigField COMMON[] = {
    F_STOP_MODE, F_STOP_VALUE, F_SHAPE, F_DIM_A, F_DIM_B, F_RUPTURE_CONFIRM, F_RUPTURE_MIN_FORCE,
    F_GAUGE_LENGTH, F_TEST_DIRECTION,
};
const ConfigField FATIGUE[] = {
    F_STOP_MODE, F_STOP_VALUE, F_SHAPE, F_DIM_A, F_DIM_B, F_CYCLES,
    F_RUPTURE_CONFIRM, F_RUPTURE_MIN_FORCE, F_TEST_DIRECTION,
};
const ConfigField FLEXURE[] = {
    F_STOP_MODE, F_STOP_VALUE, F_SHAPE, F_DIM_A, F_DIM_B, F_SPAN,
    F_RUPTURE_CONFIRM, F_RUPTURE_MIN_FORCE, F_TEST_DIRECTION,
};
const ConfigField FRICTION[] = {
    F_STOP_MODE, F_STOP_VALUE, F_SHAPE, F_DIM_A, F_DIM_B, F_NORMAL_LOAD,
    F_RUPTURE_CONFIRM, F_RUPTURE_MIN_FORCE, F_TEST_DIRECTION,
};

constexpr float PI = 3.14159265f;

} // namespace

ConfigSchema configSchemaFor(AssayType assay) {
    switch (assay) {
        case AssayType::Fatigue:
            return { FATIGUE, sizeof(FATIGUE) / sizeof(FATIGUE[0]) };
        case AssayType::Flexure:
        case AssayType::Bending:
            return { FLEXURE, sizeof(FLEXURE) / sizeof(FLEXURE[0]) };
        case AssayType::Friction:
            return { FRICTION, sizeof(FRICTION) / sizeof(FRICTION[0]) };
        case AssayType::Other:
            return { nullptr, 0 };
        default:
            return { COMMON, sizeof(COMMON) / sizeof(COMMON[0]) };
    }
}

void configDefaultsFor(AssayType assay, ConfigValue* out) {
    const ConfigSchema schema = configSchemaFor(assay);
    for (uint8_t i = 0; i < schema.count; i++) {
        const ConfigField& field = schema.fields[i];
        out[i].index = field.defaultIndex;
        out[i].number = field.defaultValue;
    }
}

int configFieldIndex(const ConfigSchema& schema, ConfigFieldId id) {
    for (uint8_t i = 0; i < schema.count; i++) {
        if (schema.fields[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

uint8_t configChoice(const ConfigSchema& schema, const ConfigValue* values, ConfigFieldId id) {
    const int i = configFieldIndex(schema, id);
    return i >= 0 ? values[i].index : 0;
}

float configNumber(const ConfigSchema& schema, const ConfigValue* values, ConfigFieldId id) {
    const int i = configFieldIndex(schema, id);
    return i >= 0 ? values[i].number : 0.0f;
}

StopMethod stopMethodFromIndex(uint8_t index) {
    switch (index) {
        case static_cast<uint8_t>(StopMethod::Force): return StopMethod::Force;
        case static_cast<uint8_t>(StopMethod::Displacement): return StopMethod::Displacement;
        case static_cast<uint8_t>(StopMethod::Rupture): return StopMethod::Rupture;
        case static_cast<uint8_t>(StopMethod::Time):
        default: return StopMethod::Time;
    }
}

float stopMethodDefaultValue(StopMethod method) {
    switch (method) {
        case StopMethod::Rupture:
            return 25.0f; // drop from the peak, in percent
        case StopMethod::Force:
        case StopMethod::Displacement:
        case StopMethod::Time:
        default:
            return 5.0f; // s, N or mm
    }
}

float specimenArea(const ConfigSchema& schema, const ConfigValue* values) {
    const uint8_t shape = configChoice(schema, values, ConfigFieldId::Shape);
    const float dimA = configNumber(schema, values, ConfigFieldId::DimA);
    const float dimB = configNumber(schema, values, ConfigFieldId::DimB);
    switch (shape) {
        case 1: // square
            return dimA * dimA;
        case 2: // rectangular
            return dimA * dimB;
        case 0: // circular
        default:
            return PI * (dimA * 0.5f) * (dimA * 0.5f);
    }
}

} // namespace celulacarga
