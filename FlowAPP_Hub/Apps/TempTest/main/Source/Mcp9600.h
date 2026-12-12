#pragma once

#include <tactility/device.h>

#include <cstddef>
#include <cstdint>

namespace temptest {

/**
 * Minimal MCP9600-E/MX driver (thermocouple EMF-to-temperature converter).
 *
 * Register map used here (MCP9600 datasheet):
 *   0x00 THMJ   hot-junction temperature, signed 16-bit, 0.0625 °C/LSB
 *   0x04 STATUS device status (not used)
 *   0x05        sensor configuration: bits 6:4 thermocouple type, bits 2:0 filter
 *   0x06        device configuration: bits 6:5 ADC resolution, bits 1:0 mode
 *   0x20        device ID/revision: high byte 0x40 (MCP9600) or 0x41 (MCP9601)
 *
 * The driver selects thermocouple type T and the maximum 18-bit conversion resolution,
 * then reads the hot-junction temperature. All I2C transfers use the 7-bit address 0x67.
 */
class Mcp9600 {
public:
    static constexpr uint8_t ADDRESS = 0x67;
    static constexpr uint8_t TYPE_T = 2;
    static constexpr uint8_t ADC_RESOLUTION_18_BIT = 0;

    explicit Mcp9600(Device* bus) : bus_(bus) {}

    /** Reads the device ID, selects type T/18-bit and verifies the configuration. */
    bool begin();

    /** Reads the hot-junction temperature in °C. Returns false on a bus error. */
    bool readTemperature(float& celsius);

    /** Reads the 16-bit device ID/revision register without changing the configuration. */
    bool probe(uint16_t& deviceId);

    /**
     * Reads the hot-junction register without requiring a valid ID and checks that the
     * value is inside the type-T range. Used as a fallback when the ID register does not
     * answer on a compatible breakout.
     */
    bool probeTemperature(float& celsius);

private:
    static constexpr uint8_t REG_HOT_JUNCTION = 0x00;
    static constexpr uint8_t REG_SENSOR_CONFIG = 0x05;
    static constexpr uint8_t REG_DEVICE_CONFIG = 0x06;
    static constexpr uint8_t REG_DEVICE_ID = 0x20;

    static constexpr uint16_t DEVICE_ID_MCP9600 = 0x40;
    static constexpr uint16_t DEVICE_ID_MCP9601 = 0x41;

    bool readRegister(uint8_t reg, uint8_t* data, size_t length);
    bool writeRegister(uint8_t reg, uint8_t value);
    bool readTemperatureRaw(float& celsius);

    Device* bus_ = nullptr;
    bool present_ = false;
    bool failureLogged_ = false;
};

} // namespace temptest
