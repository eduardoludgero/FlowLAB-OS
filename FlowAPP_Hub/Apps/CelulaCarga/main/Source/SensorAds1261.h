#pragma once

#include "Types.h"

#include <cstddef>
#include <cstdint>

struct Device;
struct GpioDescriptor;

namespace celulacarga {

/**
 * Reader for the ADS1261IRHBR (24-bit delta-sigma ADC) on the ESP32-P4.
 *
 * The ADC is bit-banged over SPI on the flat-cable header. A software clock is used
 * on purpose: it stays around 100 kHz (more tolerant of long cables than the 400 kHz
 * I2C bus) and does not require an SPI controller in the device tree.
 *
 * Wiring:
 *   CS=33, RESET=32, MISO=31, DRDY=30, MOSI=29, SCLK=28
 *
 * If the ID register does not answer, the class falls back to the simulated curve and
 * logs why. That keeps the UI usable while the cable/hardware is being checked.
 */
class SensorAds1261 {
public:
    // ── ESP32-P4 wiring ──────────────────────────────────────────────────────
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

    /** '\\n'-separated options string for lv_dropdown_set_options(). */
    static const char* rateOptions();

    /** Sets the acquisition rate (clamped to [1, 5000]) and the playback duration. */
    void begin(float sampleRateHz, float durationSec);

    /** Releases the GPIO descriptors and the GPIO controller reference. Safe to call twice. */
    void end();

    /** Seconds between two samples at the current rate. */
    float sampleIntervalSec() const;

    float sampleRateHz() const { return sampleRateHz_; }

    /** True when the ADS1261 answered and the real readout is active. */
    bool isReal() const { return real_; }

    /** Last raw 24-bit value read from the ADS1261 (valid when isReal()). */
    int32_t lastRaw() const { return lastRaw_; }

    /** Playback duration of the simulated curve (the test never runs past it). */
    float durationSec() const { return durationSec_; }

    /** Returns the next sample: real ADC data when available, simulated data otherwise. */
    Sample next(float timeSec, AssayType assay);

private:
    static constexpr uint8_t OPCODE_RESET = 0x06;
    static constexpr uint8_t OPCODE_START = 0x08;
    static constexpr uint8_t OPCODE_STOP = 0x0A;
    static constexpr uint8_t OPCODE_RDATA = 0x12;
    static constexpr uint8_t OPCODE_RREG = 0x20;
    static constexpr uint8_t OPCODE_WREG = 0x40;

    static constexpr uint8_t REG_ID = 0x00;
    static constexpr uint8_t REG_MODE0 = 0x02;
    static constexpr uint8_t REG_MODE1 = 0x03;
    static constexpr uint8_t REG_MODE2 = 0x04;
    static constexpr uint8_t REG_MODE3 = 0x05;
    static constexpr uint8_t REG_REF = 0x06;
    static constexpr uint8_t REG_IMUX = 0x0D;
    static constexpr uint8_t REG_IMAG = 0x0E;
    static constexpr uint8_t REG_PGA = 0x10;
    static constexpr uint8_t REG_INPMUX = 0x11;
    static constexpr uint8_t REG_INPBIAS = 0x12;

    static constexpr uint8_t MODE0_20_SPS_SINC4 = 0x23; // 20 SPS, SINC4
    static constexpr uint8_t MODE1_CONTINUOUS = 0x00;
    // External differential reference on AIN0 (+sense/REFP0) and AIN1 (-sense/REFN0):
    // REFENB | RMUXP=AIN0 | RMUXN=AIN1.
    static constexpr uint8_t REF_EXTERNAL_AIN0_AIN1 = 0x1A;
    static constexpr uint8_t PGA_GAIN_128 = 0x07;
    // Differential signal on AIN6 (+) and AIN7 (-): MUXP=AIN6 | MUXN=AIN7.
    static constexpr uint8_t INPMUX_AIN6_AIN7 = 0x78;

    bool beginHardware();
    void releaseHardware();

    uint8_t transfer(uint8_t out);
    uint8_t readRegister(uint8_t reg);
    void writeRegister(uint8_t reg, uint8_t value);
    void sendCommand(uint8_t command);
    bool waitDrdy(uint32_t timeoutMs);
    bool readData(int32_t& value);
    bool readRaw(int32_t& value);

    static void pinSet(GpioDescriptor* pin, bool high);
    static bool pinGet(GpioDescriptor* pin);

    float nextNoise();

    Device* gpio_ = nullptr;
    GpioDescriptor* cs_ = nullptr;
    GpioDescriptor* reset_ = nullptr;
    GpioDescriptor* clk_ = nullptr;
    GpioDescriptor* mosi_ = nullptr;
    GpioDescriptor* miso_ = nullptr;
    GpioDescriptor* drdy_ = nullptr;

    bool real_ = false;
    bool hardwareAttempted_ = false;
    uint32_t sampleCount_ = 0;
    uint32_t readFailures_ = 0;
    int32_t tareRaw_ = 0;
    int32_t lastRaw_ = 0;
    bool tareSet_ = false;

    float sampleRateHz_ = 10.0f;
    float realRateHz_ = 20.0f;
    float durationSec_ = 5.0f;
    uint32_t seed_ = 0x12345678u;
};

} // namespace celulacarga
