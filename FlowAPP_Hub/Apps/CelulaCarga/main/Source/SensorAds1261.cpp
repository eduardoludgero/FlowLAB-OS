#include "SensorAds1261.h"

#include "Assays.h"
#include "LoadCellStore.h"

#include <tactility/device.h>
#include <tactility/drivers/gpio.h>
#include <tactility/drivers/gpio_controller.h>
#include <tactility/freertos/task.h>
#include <tactility/log.h>

#include <cmath>
#include <cstdio>
#include <string>

namespace celulacarga {

namespace {
constexpr auto* TAG = "ADS1261";

/** Software SPI: five ~0.8 us delays per half-period put the clock near 100 kHz. */
constexpr uint32_t BIT_DELAY_US = 5;
constexpr uint32_t RESET_LOW_MS = 10;
constexpr uint32_t RESET_SETTLE_MS = 50;
constexpr uint32_t REF_SETTLE_MS = 50;

/** ADS1261 is a 24-bit ADC: full scale is ±2^23. */

/**
 * Short busy-wait for the bit-banged clock. The exact delay is not critical: anything
 * between ~50 kHz and ~200 kHz is fine for the flat-cable test, and the loop avoids a
 * dependency on ESP-ROM symbols that the firmware does not export.
 */
inline void busyDelayUs(uint32_t microseconds) {
    const uint32_t loops = microseconds * 60;
    for (uint32_t i = 0; i < loops; ++i) {
        __asm__ __volatile__("nop");
    }
}
} // namespace

const char* SensorAds1261::rateOptions() {
    // String literal on purpose: a function-local `static std::string` has a non-trivial
    // destructor, which pulls in `__dso_handle` — unavailable in a FlowLAB relocatable
    // app ELF (linked with -nostdlib). Keep this in sync with RATES[].
    return "2.5\n5\n10\n16.6\n20\n50\n60\n100\n400\n1200";
}

void SensorAds1261::pinSet(GpioDescriptor* pin, bool high) {
    if (pin != nullptr) {
        gpio_descriptor_set_level(pin, high);
    }
}

bool SensorAds1261::pinGet(GpioDescriptor* pin) {
    bool high = false;
    if (pin != nullptr && gpio_descriptor_get_level(pin, &high) == ERROR_NONE) {
        return high;
    }
    return false;
}

uint8_t SensorAds1261::transfer(uint8_t out) {
    uint8_t in = 0;
    for (int bit = 7; bit >= 0; --bit) {
        pinSet(mosi_, (out & (1u << bit)) != 0);
        busyDelayUs(BIT_DELAY_US);
        pinSet(clk_, true);
        busyDelayUs(BIT_DELAY_US);
        in = static_cast<uint8_t>((in << 1) | (pinGet(miso_) ? 1u : 0u));
        pinSet(clk_, false);
        busyDelayUs(BIT_DELAY_US);
    }
    return in;
}

void SensorAds1261::sendCommand(uint8_t command) {
    pinSet(cs_, false);
    busyDelayUs(BIT_DELAY_US);
    transfer(command);
    transfer(0x00);
    busyDelayUs(BIT_DELAY_US);
    pinSet(cs_, true);
    busyDelayUs(BIT_DELAY_US);
    vTaskDelay(pdMS_TO_TICKS(1));
}

uint8_t SensorAds1261::readRegister(uint8_t reg) {
    pinSet(cs_, false);
    busyDelayUs(BIT_DELAY_US);
    transfer(static_cast<uint8_t>(OPCODE_RREG | (reg & 0x1F)));
    transfer(0x00);
    const uint8_t value = transfer(0x00);
    busyDelayUs(BIT_DELAY_US);
    pinSet(cs_, true);
    busyDelayUs(BIT_DELAY_US);
    return value;
}

void SensorAds1261::writeRegister(uint8_t reg, uint8_t value) {
    pinSet(cs_, false);
    busyDelayUs(BIT_DELAY_US);
    transfer(static_cast<uint8_t>(OPCODE_WREG | (reg & 0x1F)));
    transfer(value);
    busyDelayUs(BIT_DELAY_US);
    pinSet(cs_, true);
    busyDelayUs(BIT_DELAY_US);
    vTaskDelay(pdMS_TO_TICKS(1));
}

bool SensorAds1261::waitDrdy(uint32_t timeoutMs) {
    const TickType_t start = xTaskGetTickCount();
    const TickType_t timeout = pdMS_TO_TICKS(timeoutMs);
    while (xTaskGetTickCount() - start < timeout) {
        if (!pinGet(drdy_)) return true;
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    return false;
}

bool SensorAds1261::readData(int32_t& value) {
    // Wait only for the first conversion after START. After that, poll DRDY without
    // blocking: while the ADC is still converting, return the last value. This keeps the
    // LVGL task from stalling at low rates (e.g. 20 SPS, one conversion every 50 ms).
    if (firstRead_) {
        uint32_t timeoutMs = static_cast<uint32_t>(3000.0f / (adsRateHz_ > 0.0f ? adsRateHz_ : 20.0f));
        if (timeoutMs < 250) timeoutMs = 250;
        if (!waitDrdy(timeoutMs)) return false;
        firstRead_ = false;
    } else if (pinGet(drdy_)) {
        if (++staleReads_ > 200) {
            LOG_W(TAG, "DRDY stayed high; no new conversion");
            return false;
        }
        value = lastRaw_;
        return true;
    }

    uint8_t rx[5] = { 0, 0, 0, 0, 0 };
    pinSet(cs_, false);
    busyDelayUs(BIT_DELAY_US);
    for (size_t i = 0; i < sizeof(rx); ++i) {
        rx[i] = transfer(i == 0 ? OPCODE_RDATA : 0x00);
    }
    busyDelayUs(BIT_DELAY_US);
    pinSet(cs_, true);
    busyDelayUs(BIT_DELAY_US);

    // Without STATUS/CRC: 0xFF, echo of RDATA, then three data bytes.
    int32_t raw = (static_cast<int32_t>(rx[2]) << 16) |
                  (static_cast<int32_t>(rx[3]) << 8) |
                  static_cast<int32_t>(rx[4]);
    if ((rx[2] & 0x80) != 0) {
        raw |= 0xFF000000;
    }
    value = raw;
    staleReads_ = 0;
    return true;
}

bool SensorAds1261::readRaw(int32_t& value) {
    if (real_) {
        return readData(value);
    }
    return false;
}

bool SensorAds1261::applyRate(float requestedHz) {
    size_t best = 0;
    float bestDiff = std::fabs(requestedHz - RATES[0]);
    for (size_t i = 1; i < RATE_COUNT; ++i) {
        const float diff = std::fabs(requestedHz - RATES[i]);
        if (diff < bestDiff) {
            bestDiff = diff;
            best = i;
        }
    }

    if (bestDiff > 0.01f) {
        LOG_W(TAG, "SPS %.2f is not an ADS1261 rate; using %.2f SPS", static_cast<double>(requestedHz),
            static_cast<double>(RATES[best]));
    }

    // SINC4 for the lower rates (better 50/60 Hz rejection); SINC1 at 400/1200 SPS.
    const uint8_t filter = RATES[best] <= 100.0f ? MODE0_SINC4 : MODE0_SINC1;
    const uint8_t mode0 = static_cast<uint8_t>(RATE_CODES[best].code | filter);

    sendCommand(OPCODE_STOP);
    writeRegister(REG_MODE0, mode0);
    const uint8_t readback = readRegister(REG_MODE0);

    adsRateHz_ = RATES[best];
    // The plot does not need every conversion: ~60 points/s is plenty for 24 FPS
    // (2.5 points per frame) and keeps the LVGL task responsive. The ADC itself still
    // runs at the selected rate. The full-rate path belongs in a dedicated CSV task.
    constexpr float MAX_READ_RATE_HZ = 60.0f;
    readRateHz_ = RATES[best] < 20.0f ? 20.0f : (RATES[best] > MAX_READ_RATE_HZ ? MAX_READ_RATE_HZ : RATES[best]);
    sampleRateHz_ = RATES[best];

    firstRead_ = true;
    staleReads_ = 0;
    sendCommand(OPCODE_START);

    LOG_I(TAG, "ADS1261 rate: requested %.2f -> %.2f SPS, MODE0=0x%02X (readback 0x%02X, read loop %.2f SPS)",
        static_cast<double>(requestedHz), static_cast<double>(adsRateHz_),
        static_cast<unsigned>(mode0), static_cast<unsigned>(readback),
        static_cast<double>(readRateHz_));
    return readback == mode0;
}

bool SensorAds1261::beginHardware() {
    if (real_) return true;

    if (gpio_ == nullptr && device_get_by_name("gpio0", &gpio_) != ERROR_NONE) {
        LOG_W(TAG, "gpio0 not found");
        return false;
    }

    if (cs_ == nullptr) {
        cs_ = gpio_descriptor_acquire(gpio_, PIN_SPI_CS, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
    }
    if (reset_ == nullptr) {
        reset_ = gpio_descriptor_acquire(gpio_, PIN_RESET, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
    }
    if (clk_ == nullptr) {
        clk_ = gpio_descriptor_acquire(gpio_, PIN_SPI_CLK, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
    }
    if (mosi_ == nullptr) {
        mosi_ = gpio_descriptor_acquire(gpio_, PIN_SPI_MOSI, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
    }
    if (miso_ == nullptr) {
        miso_ = gpio_descriptor_acquire(gpio_, PIN_SPI_MISO, GPIO_FLAG_DIRECTION_INPUT | GPIO_FLAG_PULL_UP, GPIO_OWNER_GPIO);
    }
    if (drdy_ == nullptr) {
        drdy_ = gpio_descriptor_acquire(gpio_, PIN_DRDY, GPIO_FLAG_DIRECTION_INPUT | GPIO_FLAG_PULL_UP, GPIO_OWNER_GPIO);
    }

    if (cs_ == nullptr || reset_ == nullptr || clk_ == nullptr || mosi_ == nullptr ||
        miso_ == nullptr || drdy_ == nullptr) {
        LOG_W(TAG, "failed to acquire one or more SPI pins (CS %d, RST %d, CLK %d, MOSI %d, MISO %d, DRDY %d)",
            PIN_SPI_CS, PIN_RESET, PIN_SPI_CLK, PIN_SPI_MOSI, PIN_SPI_MISO, PIN_DRDY);
        releaseHardware();
        return false;
    }

    pinSet(cs_, true);
    pinSet(clk_, false);
    pinSet(mosi_, false);
    pinSet(reset_, true);
    vTaskDelay(pdMS_TO_TICKS(1));

    pinSet(reset_, false);
    vTaskDelay(pdMS_TO_TICKS(RESET_LOW_MS));
    pinSet(reset_, true);
    vTaskDelay(pdMS_TO_TICKS(RESET_SETTLE_MS));

    const uint8_t id = readRegister(REG_ID);
    LOG_I(TAG, "ID register = 0x%02X (ADS1261 expects 0x8x, ADS1260 0xAx)", id);
    if ((id & 0xF0) != 0x80 && (id & 0xF0) != 0xA0) {
        LOG_W(TAG, "ADS1261 ID not recognized; check flat cable/SPI pins and 3V3/GND");
        releaseHardware();
        return false;
    }

    // Continuous conversion, external reference on AIN0/AIN1 (sense), gain 128,
    // differential signal on AIN6/AIN7. MODE0 (data rate) is written by applyRate().
    writeRegister(REG_MODE1, MODE1_CONTINUOUS);
    writeRegister(REG_MODE2, 0x00);
    writeRegister(REG_MODE3, 0x00);
    writeRegister(REG_REF, REF_EXTERNAL_AIN0_AIN1);
    vTaskDelay(pdMS_TO_TICKS(REF_SETTLE_MS));
    writeRegister(REG_PGA, PGA_GAIN_128);
    writeRegister(REG_INPMUX, INPMUX_AIN6_AIN7);
    writeRegister(REG_IMUX, 0x00);
    writeRegister(REG_IMAG, 0x00);
    writeRegister(REG_INPBIAS, 0x00);

    const uint8_t ref = readRegister(REG_REF);
    const uint8_t pga = readRegister(REG_PGA);
    const uint8_t mux = readRegister(REG_INPMUX);
    LOG_I(TAG, "config readback: REF=0x%02X PGA=0x%02X INPMUX=0x%02X", ref, pga, mux);
    if (ref != REF_EXTERNAL_AIN0_AIN1 || pga != PGA_GAIN_128 || mux != INPMUX_AIN6_AIN7) {
        LOG_W(TAG, "ADS1261 register readback differs from the requested configuration");
    }

    real_ = true;
    if (!applyRate(sampleRateHz_)) {
        LOG_W(TAG, "ADS1261 rate readback mismatch");
    }

    LOG_I(TAG, "ADS1261 ready: ext ref AIN0/AIN1, gain 128, signal AIN6/AIN7");
    return true;
}

void SensorAds1261::releaseHardware() {
    if (cs_ != nullptr) { gpio_descriptor_release(cs_); cs_ = nullptr; }
    if (reset_ != nullptr) { gpio_descriptor_release(reset_); reset_ = nullptr; }
    if (clk_ != nullptr) { gpio_descriptor_release(clk_); clk_ = nullptr; }
    if (mosi_ != nullptr) { gpio_descriptor_release(mosi_); mosi_ = nullptr; }
    if (miso_ != nullptr) { gpio_descriptor_release(miso_); miso_ = nullptr; }
    if (drdy_ != nullptr) { gpio_descriptor_release(drdy_); drdy_ = nullptr; }
    if (gpio_ != nullptr) { device_put(gpio_); gpio_ = nullptr; }
    real_ = false;
}

void SensorAds1261::setLoadCell(float capacityKg, float sensitivityMvPerV) {
    LoadCellProfile profile;
    profile.capacityKg = capacityKg;
    profile.sensitivityMvPerV = sensitivityMvPerV;
    const float scale = loadCellForceNPerCount(profile);
    if (scale > 0.0f) {
        forceNPerCount_ = scale;
    }
    LOG_I(TAG, "load cell: %.3g kg, %.3g mV/V -> %.6f N/count",
          static_cast<double>(capacityKg), static_cast<double>(sensitivityMvPerV),
          static_cast<double>(forceNPerCount_));
}

void SensorAds1261::begin(float sampleRateHz, float durationSec) {
    if (sampleRateHz < RATES[0]) sampleRateHz = RATES[0];
    if (sampleRateHz > RATES[RATE_COUNT - 1]) sampleRateHz = RATES[RATE_COUNT - 1];
    sampleRateHz_ = sampleRateHz;
    if (durationSec < 0.1f) durationSec = 0.1f;
    durationSec_ = durationSec;
    seed_ = 0x12345678u;
    tareSet_ = false;
    lastRaw_ = 0;

    if (!real_ && !hardwareAttempted_) {
        hardwareAttempted_ = true;
        if (beginHardware()) {
            LOG_I(TAG, "real acquisition enabled (bit-bang SPI, ~100 kHz)");
        } else {
            // Allow the next Start/rate change to retry, e.g. after reseating the flat cable.
            hardwareAttempted_ = false;
            LOG_W(TAG, "ADS1261 unavailable; using simulated curve");
        }
    } else if (real_) {
        applyRate(sampleRateHz_);
    }
}

void SensorAds1261::end() {
    releaseHardware();
    hardwareAttempted_ = false;
}

float SensorAds1261::sampleIntervalSec() const {
    const float rate = real_ ? readRateHz_ : sampleRateHz_;
    return 1.0f / static_cast<float>(rate);
}

float SensorAds1261::nextNoise() {
    // Small deterministic LCG, uniform in [-1, 1].
    seed_ = seed_ * 1664525u + 1013904223u;
    const uint32_t v = (seed_ >> 8) & 0xFFFFu;
    return static_cast<float>(v) / 32768.0f - 1.0f;
}

Sample SensorAds1261::next(float timeSec, AssayType assay) {
    if (real_) {
        int32_t raw = 0;
        if (readRaw(raw)) {
            if (!tareSet_) {
                tareRaw_ = raw;
                tareSet_ = true;
                LOG_I(TAG, "bring-up tare: raw=%ld counts", static_cast<long>(tareRaw_));
                LOG_I(TAG, "bring-up plot: X=time, Y=(raw-tare)*%.6f N (not real displacement)",
                      static_cast<double>(forceNPerCount_));
            }
            lastRaw_ = raw;
            if ((sampleCount_++ % 10) == 0) {
                LOG_I(TAG, "raw = %ld counts, delta = %ld", static_cast<long>(raw),
                    static_cast<long>(raw - tareRaw_));
            }

            // Bring-up mapping: the real displacement channel is not wired yet. Use the
            // elapsed time as X so the curve fills the plot. Y uses the selected load-cell
            // profile (capacity and mV/V at 5 V excitation); the result is not yet calibrated
            // against a reference dynamometer, only converted from the profile's nominal data.
            const AssayProfile& profile = assayProfile(assay);
            const float direction = profile.sign < 0 ? -1.0f : 1.0f;
            const float forceN = direction * static_cast<float>(raw - tareRaw_) * forceNPerCount_;
            const float displacementMm = direction * timeSec * (profile.maxDispMm / durationSec_);
            return Sample{ timeSec, forceN, displacementMm };
        }
        if (readFailures_++ == 0) {
            LOG_W(TAG, "read failed (DRDY timeout); falling back to simulation");
        }
        real_ = false;
    }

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
