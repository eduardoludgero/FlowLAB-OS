#include "Mcp9600.h"

#include <tactility/drivers/i2c_controller.h>
#include <tactility/freertos/task.h>
#include <tactility/log.h>

#include <cstddef>

namespace temptest {

namespace {
constexpr auto* TAG = "TempTest";
constexpr TickType_t I2C_TIMEOUT = pdMS_TO_TICKS(50);
// At 18 bits one conversion takes about 63 ms (125 ms worst case). Waiting longer than
// that before the first read guarantees the value was produced with type T already set.
constexpr uint32_t CONFIG_SETTLE_MS = 150;
// Some MCP9600 breakouts/level shifters do not tolerate a repeated START between the
// register-pointer write and the read. The fallback uses STOP + a small delay instead.
constexpr uint32_t REGISTER_POINTER_SETTLE_MS = 3;
constexpr float TYPE_T_MIN_C = -200.0f;
constexpr float TYPE_T_MAX_C = 400.0f;
} // namespace

bool Mcp9600::readRegister(uint8_t reg, uint8_t* data, size_t length) {
    if (bus_ == nullptr || data == nullptr || length == 0) return false;

    if (i2c_controller_read_register(bus_, ADDRESS, reg, data, length, I2C_TIMEOUT) == ERROR_NONE) {
        return true;
    }

    if (i2c_controller_write(bus_, ADDRESS, &reg, 1, I2C_TIMEOUT) != ERROR_NONE) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(REGISTER_POINTER_SETTLE_MS));
    return i2c_controller_read(bus_, ADDRESS, data, length, I2C_TIMEOUT) == ERROR_NONE;
}

bool Mcp9600::writeRegister(uint8_t reg, uint8_t value) {
    if (bus_ == nullptr) return false;
    return i2c_controller_write_register(bus_, ADDRESS, reg, &value, 1, I2C_TIMEOUT) == ERROR_NONE;
}

bool Mcp9600::probe(uint16_t& deviceId) {
    uint8_t id[2] = { 0, 0 };
    if (!readRegister(REG_DEVICE_ID, id, sizeof(id))) {
        deviceId = 0;
        return false;
    }
    deviceId = static_cast<uint16_t>((static_cast<uint16_t>(id[0]) << 8) | id[1]);
    return true;
}

bool Mcp9600::readTemperatureRaw(float& celsius) {
    uint8_t raw[2] = { 0, 0 };
    if (!readRegister(REG_HOT_JUNCTION, raw, sizeof(raw))) return false;

    const auto rawValue = static_cast<int16_t>((static_cast<uint16_t>(raw[0]) << 8) | raw[1]);
    celsius = static_cast<float>(rawValue) * 0.0625f;
    return true;
}

bool Mcp9600::probeTemperature(float& celsius) {
    float value = 0.0f;
    if (!readTemperatureRaw(value)) return false;
    if (value < TYPE_T_MIN_C || value > TYPE_T_MAX_C) return false;
    celsius = value;
    return true;
}

bool Mcp9600::begin() {
    present_ = false;
    if (bus_ == nullptr) return false;

    uint16_t deviceId = 0;
    const bool idValid = probe(deviceId);

    if (idValid) {
        const uint8_t family = static_cast<uint8_t>(deviceId >> 8);
        if (family != DEVICE_ID_MCP9600 && family != DEVICE_ID_MCP9601) {
            LOG_W(TAG, "Unexpected device ID 0x%04X at 0x%02X (expected 0x40xx/0x41xx)",
                static_cast<unsigned>(deviceId), static_cast<unsigned>(ADDRESS));
            return false;
        }
    } else {
        // A missing ID register is not necessarily a dead sensor: some compatible
        // breakouts answer the temperature register but not 0x20. Only continue when the
        // hot-junction value is plausible for a type-T thermocouple.
        float fallback = 0.0f;
        if (!probeTemperature(fallback)) {
            if (!failureLogged_) {
                LOG_W(TAG, "MCP9600 did not answer at 0x%02X (ID and temperature registers failed)",
                    static_cast<unsigned>(ADDRESS));
                failureLogged_ = true;
            }
            return false;
        }
        LOG_W(TAG, "MCP9600 ID register did not answer at 0x%02X; temperature register reads %.4f °C, continuing",
            static_cast<unsigned>(ADDRESS), fallback);
    }

    // Thermocouple type T (bits 6:4 = 010) and no digital filter (bits 2:0 = 000).
    const uint8_t sensorConfig = static_cast<uint8_t>(TYPE_T << 4);
    if (!writeRegister(REG_SENSOR_CONFIG, sensorConfig)) {
        LOG_W(TAG, "Failed to write sensor configuration");
        return false;
    }

    // Normal mode (bits 1:0 = 00), one sample per conversion (bits 4:2 = 000),
    // 18-bit ADC resolution (bits 6:5 = 00) and 0.0625 °C cold-junction resolution (bit 7 = 0).
    const uint8_t deviceConfig = static_cast<uint8_t>(ADC_RESOLUTION_18_BIT << 5);
    if (!writeRegister(REG_DEVICE_CONFIG, deviceConfig)) {
        LOG_W(TAG, "Failed to write device configuration");
        return false;
    }

    vTaskDelay(pdMS_TO_TICKS(CONFIG_SETTLE_MS));

    uint8_t readback = 0;
    if (!readRegister(REG_SENSOR_CONFIG, &readback, 1)) {
        LOG_W(TAG, "Failed to read back sensor configuration");
        return false;
    }
    if (((readback >> 4) & 0x07) != TYPE_T) {
        LOG_E(TAG, "Thermocouple type readback mismatch: 0x%02X", static_cast<unsigned>(readback));
        return false;
    }

    if (!readRegister(REG_DEVICE_CONFIG, &readback, 1)) {
        LOG_W(TAG, "Failed to read back device configuration");
        return false;
    }
    if (((readback >> 5) & 0x03) != ADC_RESOLUTION_18_BIT) {
        LOG_E(TAG, "ADC resolution readback mismatch: 0x%02X", static_cast<unsigned>(readback));
        return false;
    }

    present_ = true;
    failureLogged_ = false;
    if (idValid) {
        LOG_I(TAG, "MCP9600 ready at 0x%02X: type T, 18-bit ADC, ID 0x%04X",
            static_cast<unsigned>(ADDRESS), static_cast<unsigned>(deviceId));
    } else {
        LOG_I(TAG, "MCP9600 ready at 0x%02X: type T, 18-bit ADC (ID unavailable)",
            static_cast<unsigned>(ADDRESS));
    }
    return true;
}

bool Mcp9600::readTemperature(float& celsius) {
    if (!present_) return false;
    return readTemperatureRaw(celsius);
}

} // namespace temptest
