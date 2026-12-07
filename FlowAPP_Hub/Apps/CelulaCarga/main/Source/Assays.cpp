#include "Assays.h"

#include <cctype>
#include <cstring>

namespace celulacarga {

namespace {

// Curve shapes, in normalized force / displacement. The first point is always the origin and the
// last one is the end of the test; the middle points carry the personality of each essay (yield
// drop, stick-slip, buckling peaks, peel plateau...).

constexpr CurvePoint TRACTION[] = {
    { 0.00f, 0.00f }, { 0.55f, 0.15f }, { 0.80f, 0.30f }, { 1.00f, 0.52f },
    { 0.78f, 0.72f }, { 0.58f, 0.88f }, { 0.52f, 1.00f },
};

constexpr CurvePoint COMPRESSION[] = {
    { 0.00f, 0.00f }, { 0.35f, 0.20f }, { 0.60f, 0.42f }, { 0.82f, 0.70f },
    { 1.00f, 1.00f },
};

constexpr CurvePoint BENDING[] = {
    { 0.00f, 0.00f }, { 0.45f, 0.15f }, { 0.80f, 0.32f }, { 1.00f, 0.45f },
    { 0.60f, 0.62f }, { 0.35f, 0.82f }, { 0.25f, 1.00f },
};

constexpr CurvePoint FLEXURE[] = {
    { 0.00f, 0.00f }, { 0.50f, 0.18f }, { 0.85f, 0.34f }, { 1.00f, 0.50f },
    { 0.45f, 0.72f }, { 0.30f, 1.00f },
};

constexpr CurvePoint SHEAR[] = {
    { 0.00f, 0.00f }, { 0.60f, 0.20f }, { 0.90f, 0.38f }, { 1.00f, 0.52f },
    { 0.95f, 0.80f }, { 0.92f, 1.00f },
};

constexpr CurvePoint PULL_OUT[] = {
    { 0.00f, 0.00f }, { 0.30f, 0.25f }, { 0.65f, 0.50f }, { 0.95f, 0.72f },
    { 1.00f, 0.85f }, { 0.35f, 0.95f }, { 0.15f, 1.00f },
};

constexpr CurvePoint ADHESION[] = {
    { 0.00f, 0.00f }, { 0.55f, 0.12f }, { 0.90f, 0.35f }, { 1.00f, 0.55f },
    { 0.90f, 0.80f }, { 0.45f, 0.95f }, { 0.10f, 1.00f },
};

constexpr CurvePoint PEEL[] = {
    { 0.00f, 0.00f }, { 0.70f, 0.10f }, { 1.00f, 0.30f }, { 0.95f, 0.50f },
    { 1.00f, 0.70f }, { 0.92f, 0.90f }, { 0.60f, 1.00f },
};

constexpr CurvePoint FRICTION[] = {
    { 0.00f, 0.00f }, { 0.30f, 0.15f }, { 0.55f, 0.30f }, { 0.45f, 0.45f },
    { 0.60f, 0.60f }, { 0.50f, 0.75f }, { 0.55f, 0.90f }, { 0.45f, 1.00f },
};

constexpr CurvePoint CRUSHING[] = {
    { 0.00f, 0.00f }, { 0.55f, 0.15f }, { 0.40f, 0.28f }, { 0.70f, 0.40f },
    { 0.55f, 0.55f }, { 0.85f, 0.70f }, { 0.75f, 0.85f }, { 1.00f, 1.00f },
};

constexpr CurvePoint DEEP_DRAWING[] = {
    { 0.00f, 0.00f }, { 0.35f, 0.18f }, { 0.70f, 0.35f }, { 0.95f, 0.50f },
    { 0.85f, 0.65f }, { 0.95f, 0.80f }, { 0.90f, 1.00f },
};

// The fatigue test is cyclic: the keyframes are unused, but the array keeps the table uniform.
constexpr CurvePoint FATIGUE[] = {
    { 0.00f, 0.00f }, { 1.00f, 1.00f },
};

constexpr AssayProfile PROFILES[] = {
    { AssayType::Adhesion,    350.0f, 22.0f, +1, 0, ADHESION,     7 },
    { AssayType::PullOut,    1200.0f, 10.0f, +1, 0, PULL_OUT,     7 },
    { AssayType::Friction,    180.0f, 32.0f, +1, 0, FRICTION,     8 },
    { AssayType::Shear,       900.0f,  8.0f, +1, 0, SHEAR,        6 },
    { AssayType::Compression, 2000.0f, 12.0f, -1, 0, COMPRESSION, 5 },
    { AssayType::Peel,        260.0f, 28.0f, +1, 0, PEEL,         7 },
    { AssayType::Bending,     600.0f, 18.0f, +1, 0, BENDING,      7 },
    { AssayType::DeepDrawing, 1500.0f, 20.0f, +1, 0, DEEP_DRAWING, 7 },
    { AssayType::Crushing,   1800.0f, 25.0f, -1, 0, CRUSHING,     8 },
    { AssayType::Fatigue,     800.0f,  6.0f, +1, 1, FATIGUE,      2 },
    { AssayType::Flexure,     700.0f, 14.0f, +1, 0, FLEXURE,      6 },
    { AssayType::Traction,   1500.0f, 35.0f, +1, 0, TRACTION,     7 },
};

/** Lower-case stem of an asset file name, with '-'/'_' as spaces and "ensaio de " removed. */
std::string normalizedStem(const std::string& fileName) {
    std::string stem = fileName;
    const size_t dot = stem.find_last_of('.');
    if (dot != std::string::npos) stem.resize(dot);

    std::string out;
    bool pendingSpace = false;
    for (const char c : stem) {
        if (c == '-' || c == '_' || c == ' ') {
            pendingSpace = !out.empty();
            continue;
        }
        if (pendingSpace) {
            out += ' ';
            pendingSpace = false;
        }
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    constexpr const char* PREFIX = "ensaio de ";
    if (out.rfind(PREFIX, 0) == 0) out.erase(0, strlen(PREFIX));
    return out;
}

} // namespace

const AssayProfile& assayProfile(AssayType assay) {
    for (const AssayProfile& profile : PROFILES) {
        if (profile.assay == assay) return profile;
    }
    return PROFILES[sizeof(PROFILES) / sizeof(PROFILES[0]) - 1]; // traction
}

AssayType assayTypeForName(const std::string& fileName) {
    const std::string stem = normalizedStem(fileName);
    if (stem == "aderencia") return AssayType::Adhesion;
    if (stem == "arrancamento") return AssayType::PullOut;
    if (stem == "atrito") return AssayType::Friction;
    if (stem == "cisalhamento") return AssayType::Shear;
    if (stem == "compressao") return AssayType::Compression;
    if (stem == "descolamento") return AssayType::Peel;
    if (stem == "dobramento") return AssayType::Bending;
    if (stem == "embutimento") return AssayType::DeepDrawing;
    if (stem == "esmagamento") return AssayType::Crushing;
    if (stem == "fadiga") return AssayType::Fatigue;
    if (stem == "flexao") return AssayType::Flexure;
    if (stem == "tracao") return AssayType::Traction;
    return AssayType::Other;
}

} // namespace celulacarga
