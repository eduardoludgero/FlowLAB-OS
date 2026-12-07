#pragma once

#include "Types.h"

#include <string>

namespace celulacarga {

/** One keyframe of a simulated force/displacement curve, both normalized to 0..1. */
struct CurvePoint {
    float force;
    float disp;
};

/**
 * How an essay is simulated: the axis scales, the direction (tensile or compressive) and the shape
 * of the curve. The keyframes are played back over RUN_DURATION_SEC, so every test draws its own
 * characteristic curve instead of the same asymptotic rise.
 */
struct AssayProfile {
    AssayType assay;
    /** Full scale of the force axis, in newtons (plotted with a small headroom). */
    float maxForceN;
    /** Full scale of the displacement axis, in millimetres. */
    float maxDispMm;
    /** +1 for a tensile test, -1 for a compressive one (the curve is mirrored). */
    int8_t sign;
    /** 1 for a cyclic test (fatigue): the keyframes are replaced by an oscillation. */
    uint8_t cyclic;
    const CurvePoint* points;
    uint8_t count;
};

/** @return the profile of an assay; unknown assays fall back to the traction profile. */
const AssayProfile& assayProfile(AssayType assay);

/** Maps an asset file name ("Ensaio-de-Flexao.svg") to the assay it runs. */
AssayType assayTypeForName(const std::string& fileName);

} // namespace celulacarga
