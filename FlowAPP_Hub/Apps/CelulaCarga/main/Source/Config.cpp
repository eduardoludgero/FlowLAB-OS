#include "Config.h"

namespace celulacarga {

namespace {

// Numeric option series (parallel to the option strings below). The selected index is read back
// through configNumber() as values[index].
constexpr float V_STOP[]   = { 1.0f, 2.0f, 5.0f, 10.0f, 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f };
constexpr float V_DIM_A[]  = { 6.0f, 8.0f, 10.0f, 12.7f, 16.0f, 20.0f, 25.0f, 32.0f, 40.0f, 50.0f };
constexpr float V_DIM_B[]  = { 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 5.0f, 8.0f, 10.0f };
constexpr float V_CYCLES[] = { 10.0f, 100.0f, 1000.0f, 10000.0f, 100000.0f };
constexpr float V_SPAN[]   = { 50.0f, 80.0f, 96.0f, 100.0f, 150.0f, 200.0f };
constexpr float V_NORMAL[] = { 10.0f, 20.0f, 50.0f, 100.0f, 200.0f, 500.0f };

constexpr ConfigField F_STOP_MODE = {
    ConfigFieldId::StopMode, "Stop when",
    "Time\nForce\nDisplacement", nullptr, 0, 3,
};
constexpr ConfigField F_STOP_VALUE = {
    ConfigFieldId::StopValue, "Stop value",
    "1\n2\n5\n10\n20\n50\n100\n200\n500\n1000\n2000", V_STOP, 2, 11,
};
constexpr ConfigField F_SHAPE = {
    ConfigFieldId::Shape, "Specimen shape",
    "Circular\nSquare\nRectangular", nullptr, 0, 3,
};
constexpr ConfigField F_DIM_A = {
    ConfigFieldId::DimA, "Width / diameter",
    "6\n8\n10\n12.7\n16\n20\n25\n32\n40\n50", V_DIM_A, 3, 10,
};
constexpr ConfigField F_DIM_B = {
    ConfigFieldId::DimB, "Thickness",
    "0.5\n1\n1.5\n2\n3\n5\n8\n10", V_DIM_B, 4, 8,
};
constexpr ConfigField F_CYCLES = {
    ConfigFieldId::Cycles, "Cycles",
    "10\n100\n1000\n10000\n100000", V_CYCLES, 2, 5,
};
constexpr ConfigField F_SPAN = {
    ConfigFieldId::Span, "Span",
    "50\n80\n96\n100\n150\n200", V_SPAN, 2, 6,
};
constexpr ConfigField F_NORMAL_LOAD = {
    ConfigFieldId::NormalLoad, "Normal load",
    "10\n20\n50\n100\n200\n500", V_NORMAL, 2, 6,
};

// Field lists per assay. Most assays share the same five fields; the ones below add the field that
// only their test method needs.
const ConfigField COMMON[] = { F_STOP_MODE, F_STOP_VALUE, F_SHAPE, F_DIM_A, F_DIM_B };
const ConfigField FATIGUE[] = { F_STOP_MODE, F_STOP_VALUE, F_SHAPE, F_DIM_A, F_DIM_B, F_CYCLES };
const ConfigField FLEXURE[] = { F_STOP_MODE, F_STOP_VALUE, F_SHAPE, F_DIM_A, F_DIM_B, F_SPAN };
const ConfigField FRICTION[] = { F_STOP_MODE, F_STOP_VALUE, F_SHAPE, F_DIM_A, F_DIM_B, F_NORMAL_LOAD };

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
        out[i].index = schema.fields[i].defaultIndex;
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
    if (i < 0) return 0.0f;
    const ConfigField& field = schema.fields[i];
    const uint8_t index = values[i].index < field.count ? values[i].index : 0;
    return field.values != nullptr ? field.values[index] : static_cast<float>(index);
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
