#include "SensorAds1261.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace celulacarga {

const char* SensorAds1261::rateOptions() {
    // String literal on purpose: a function-local `static std::string` has a non-trivial
    // destructor, which pulls in `__dso_handle` — unavailable in a Tactility relocatable
    // app ELF (linked with -nostdlib). Keep this in sync with RATES[].
    return "1\n2.5\n5\n10\n20\n50\n100\n200\n400\n800\n1200\n2400\n4800\n5000";
}

void SensorAds1261::begin(float sampleRateHz) {
    if (sampleRateHz < 1.0f) sampleRateHz = 1.0f;
    if (sampleRateHz > 5000.0f) sampleRateHz = 5000.0f;
    sampleRateHz_ = sampleRateHz;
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
    // Asymptotic rise toward full scale, with a small ripple and noise.
    constexpr float TAU = 4.0f;
    const float progress = 1.0f - std::exp(-timeSec / TAU);
    float force = FULL_SCALE_FORCE_N * progress
                + 0.02f * FULL_SCALE_FORCE_N * std::sin(timeSec * 2.5f)
                + 0.008f * FULL_SCALE_FORCE_N * nextNoise();
    if (force < 0.0f) force = 0.0f;
    if (force > FULL_SCALE_FORCE_N) force = FULL_SCALE_FORCE_N;

    // Linear elastic relation force -> displacement, plus a small ripple.
    float displacement = (force / FULL_SCALE_FORCE_N) * FULL_SCALE_DISPLACEMENT_MM
                       + 0.002f * FULL_SCALE_DISPLACEMENT_MM * std::sin(timeSec * 5.0f);

    if (assay == AssayType::Compression) {
        force = -force;
        displacement = -displacement;
    }

    return Sample{ timeSec, force, displacement };
}

} // namespace celulacarga
