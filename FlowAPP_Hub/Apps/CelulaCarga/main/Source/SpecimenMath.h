#pragma once

#include "Config.h"

namespace celulacarga {

/**
 * Geometry of the specimen for the current assay. Dimensions are in mm; areas are mm² and
 * second moments of area are mm⁴.
 */
struct SpecimenGeometry {
    uint8_t shape = 0;          // 0 circular, 1 square, 2 rectangular
    float dimA = 0.0f;          // diameter, side or width
    float dimB = 0.0f;          // thickness (rectangular only)
    float areaMm2 = 0.0f;
    float inertiaMm4 = 0.0f;    // second moment of area
    float outerFiberMm = 0.0f;  // distance from the neutral axis to the outer fibre
    float spanMm = 0.0f;        // flexure support span
    float gaugeLengthMm = 0.0f; // traction initial length
};

/** Reads and computes the geometry from the assay configuration. */
SpecimenGeometry specimenGeometryFor(AssayType assay, const ConfigSchema& schema, const ConfigValue* values);

float tractionStressMPa(float forceN, const SpecimenGeometry& geometry);
float tractionStrain(float displacementMm, const SpecimenGeometry& geometry);
float tractionElasticModulusMPa(float forceN, float displacementMm, const SpecimenGeometry& geometry);

float flexureMomentNmm(float forceN, const SpecimenGeometry& geometry);
float flexureStressMPa(float forceN, const SpecimenGeometry& geometry);
float flexureElasticModulusMPa(float forceN, float displacementMm, const SpecimenGeometry& geometry);

} // namespace celulacarga
