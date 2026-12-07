#pragma once

#include "Types.h"

#include <cstddef>
#include <cstdint>

namespace celulacarga {

/**
 * Reader for the ADS1261IRHBR (24-bit delta-sigma ADC) over SPI, on the ESP32-P4.
 *
 * The SPI protocol is NOT implemented yet: the readout is simulated so the UI, the plot
 * and the CSV pipeline can be developed first. The pin mapping below is the real wiring
 * and is reserved for the future SPI driver.
 */
class SensorAds1261 {
public:
    // ── ESP32-P4 wiring (reserved for the future SPI driver) ──────────────────
    static constexpr int PIN_SPI_CS   = 33;
    static constexpr int PIN_RESET    = 32;
    static constexpr int PIN_SPI_MISO = 31;
    static constexpr int PIN_DRDY     = 30;
    static constexpr int PIN_SPI_MOSI = 29;
    static constexpr int PIN_SPI_CLK  = 28;

    /** Acquisition rates (S/s) offered by the combobox, from 1 to 5000 S/s. */
    static constexpr float RATES[] = {
        1.0f, 2.5f, 5.0f, 10.0f, 20.0f, 50.0f, 100.0f, 200.0f,
        400.0f, 800.0f, 1200.0f, 2400.0f, 4800.0f, 5000.0f,
    };
    static constexpr size_t RATE_COUNT = sizeof(RATES) / sizeof(RATES[0]);
    static constexpr size_t DEFAULT_RATE_INDEX = 3; // 10 S/s

    /** '\n'-separated options string for lv_dropdown_set_options(). */
    static const char* rateOptions();

    /** Sets the acquisition rate (clamped to [1, 5000]) and the playback duration, and resets the generator. */
    void begin(float sampleRateHz, float durationSec);

    /** Seconds between two samples at the current rate. */
    float sampleIntervalSec() const;

    float sampleRateHz() const { return sampleRateHz_; }

    /** Playback duration of the simulated curve (the test never runs past it). */
    float durationSec() const { return durationSec_; }

    /** Returns the next simulated sample at absolute time `timeSec`. */
    Sample next(float timeSec, AssayType assay);

private:
    float nextNoise();

    float sampleRateHz_ = 10.0f;
    float durationSec_ = 5.0f;
    uint32_t seed_ = 0x12345678u;
};

} // namespace celulacarga
