#include "SensorAds1261.h"

#include "Assays.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace celulacarga {

const char* SensorAds1261::rateOptions() {
    // String literal on purpose: a function-local `static std::string` has a non-trivial
    // destructor, which pulls in `__dso_handle` — unavailable in a FlowLAB relocatable
    // app ELF (linked with -nostdlib). Keep this in sync with RATES[].
    return "1\n2.5\n5\n10\n20\n50\n100\n200\n400\n800\n1200\n2400\n4800\n5000";
}

void SensorAds1261::begin(float sampleRateHz, float durationSec) {
    if (sampleRateHz < 1.0f) sampleRateHz = 1.0f;
    if (sampleRateHz > 5000.0f) sampleRateHz = 5000.0f;
    sampleRateHz_ = sampleRateHz;
    if (durationSec < 0.1f) durationSec = 0.1f;
    durationSec_ = durationSec;
    seed_ = 0x12345678u;
}

float SensorAds1261::sampleIntervalSec() const {
    return 1.0f / static_cast<float>(sampleRateHz_);
}

float SensorAds1261::nextNoise() {
    // Small deterministic LCG, uniform in [-1, 1].
    seed_ = seed_ * 1664525u + 1013904223u;
    const uint32_t v = (seed_ >> 8) & 0xFFFFu;
    return static_cast<float>(v) / 32768.0f - 1.0f;
}

Sample SensorAds1261::next(float timeSec, AssayType assay) {
    const AssayProfile& profile = assayProfile(assay);

    // Every test is played back over the configured duration, so the curve is complete when it ends.
    const float duration = durationSec_;
    float t = timeSec;
    if (t < 0.0f) t = 0.0f;
    if (t > duration) t = duration;
    const float progress = t / duration;

    float forceN = 0.0f;
    float dispMm = 0.0f;

    if (profile.cyclic != 0) {
        // Fatigue: the force oscillates while the displacement creeps forward, which the plot shows
        // as a band instead of a single line.
        constexpr float TWO_PI = 6.2831853f;
        constexpr float CYCLES = 6.0f;
        const float osc = std::sin(TWO_PI * CYCLES * progress);
        forceN = profile.maxForceN * (0.35f + 0.30f * osc);
        dispMm = profile.maxDispMm * (0.85f * progress + 0.05f * osc);
    } else {
        // Walk the keyframes: each one is a fraction of the run, and the shape between two of them
        // is a straight line.
        const int last = profile.count > 1 ? profile.count - 1 : 0;
        float keyPos = progress * static_cast<float>(last);
        int index = static_cast<int>(keyPos);
        if (index < 0) index = 0;
        if (index > last - 1) index = last > 0 ? last - 1 : 0;
        const float fraction = keyPos - static_cast<float>(index);

        const CurvePoint a = profile.points[index];
        const CurvePoint b = profile.points[index + (last > 0 ? 1 : 0)];
        const float shapeForce = a.force + (b.force - a.force) * fraction;
        const float shapeDisp = a.disp + (b.disp - a.disp) * fraction;

        forceN = profile.maxForceN * shapeForce;
        dispMm = profile.maxDispMm * shapeDisp;
    }

    // A little transducer noise, so the curve looks measured rather than drawn.
    forceN += profile.maxForceN * 0.006f * nextNoise();
    dispMm += profile.maxDispMm * 0.004f * nextNoise();

    if (profile.sign < 0) {
        forceN = -forceN;
        dispMm = -dispMm;
    }

    return Sample{ timeSec, forceN, dispMm };
}

} // namespace celulacarga