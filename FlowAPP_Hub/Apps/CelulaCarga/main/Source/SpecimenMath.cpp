#include "SpecimenMath.h"

#include "Types.h"

#include <cmath>

namespace celulacarga {

namespace {

constexpr float PI = 3.14159265f;

} // namespace

SpecimenGeometry specimenGeometryFor(AssayType assay, const ConfigSchema& schema, const ConfigValue* values) {
    SpecimenGeometry geometry;
    geometry.shape = configChoice(schema, values, ConfigFieldId::Shape);
    geometry.dimA = configNumber(schema, values, ConfigFieldId::DimA);
    geometry.dimB = configNumber(schema, values, ConfigFieldId::DimB);
    geometry.spanMm = configNumber(schema, values, ConfigFieldId::Span);
    geometry.gaugeLengthMm = configNumber(schema, values, ConfigFieldId::GaugeLength);

    switch (geometry.shape) {
        case 1: // square
            geometry.areaMm2 = geometry.dimA * geometry.dimA;
            geometry.inertiaMm4 = geometry.dimA * geometry.dimA * geometry.dimA * geometry.dimA / 12.0f;
            geometry.outerFiberMm = geometry.dimA * 0.5f;
            break;
        case 2: // rectangular
            geometry.areaMm2 = geometry.dimA * geometry.dimB;
            geometry.inertiaMm4 = geometry.dimA * geometry.dimB * geometry.dimB * geometry.dimB / 12.0f;
            geometry.outerFiberMm = geometry.dimB * 0.5f;
            break;
        case 0: // circular
        default:
            geometry.areaMm2 = PI * geometry.dimA * geometry.dimA * 0.25f;
            geometry.inertiaMm4 = PI * geometry.dimA * geometry.dimA * geometry.dimA * geometry.dimA / 64.0f;
            geometry.outerFiberMm = geometry.dimA * 0.5f;
            break;
    }

    // These two inputs only make sense for the corresponding assay. Keeping them zero elsewhere
    // makes the derived formulas fall back to zero instead of using an unrelated field.
    if (assay != AssayType::Flexure && assay != AssayType::Bending) {
        geometry.spanMm = 0.0f;
    }
    if (assay != AssayType::Traction) {
        geometry.gaugeLengthMm = 0.0f;
    }
    return geometry;
}

float tractionStressMPa(float forceN, const SpecimenGeometry& geometry) {
    return geometry.areaMm2 > 0.0f ? forceN / geometry.areaMm2 : 0.0f;
}

float tractionStrain(float displacementMm, const SpecimenGeometry& geometry) {
    return geometry.gaugeLengthMm > 0.0f ? displacementMm / geometry.gaugeLengthMm : 0.0f;
}

float tractionElasticModulusMPa(float forceN, float displacementMm, const SpecimenGeometry& geometry) {
    const float strain = tractionStrain(displacementMm, geometry);
    if (std::fabs(strain) <= 1.0e-9f) return 0.0f;
    return tractionStressMPa(forceN, geometry) / strain;
}

float flexureMomentNmm(float forceN, const SpecimenGeometry& geometry) {
    return geometry.spanMm > 0.0f ? forceN * geometry.spanMm * 0.25f : 0.0f;
}

float flexureStressMPa(float forceN, const SpecimenGeometry& geometry) {
    if (geometry.spanMm <= 0.0f || geometry.inertiaMm4 <= 0.0f || geometry.outerFiberMm <= 0.0f) {
        return 0.0f;
    }
    return flexureMomentNmm(forceN, geometry) * geometry.outerFiberMm / geometry.inertiaMm4;
}

float flexureElasticModulusMPa(float forceN, float displacementMm, const SpecimenGeometry& geometry) {
    if (geometry.spanMm <= 0.0f || geometry.inertiaMm4 <= 0.0f || std::fabs(displacementMm) <= 1.0e-9f) {
        return 0.0f;
    }
    const float span3 = geometry.spanMm * geometry.spanMm * geometry.spanMm;
    return std::fabs(forceN) * span3 / (48.0f * geometry.inertiaMm4 * std::fabs(displacementMm));
}

} // namespace celulacarga
