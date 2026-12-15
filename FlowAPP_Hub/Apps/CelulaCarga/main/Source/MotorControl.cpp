#include "MotorControl.h"

#include "Types.h"

#include <app/paths.h>
#include <driver/ledc.h>
#include <tactility/device.h>
#include <tactility/drivers/esp32_pwm_ledc.h>
#include <tactility/drivers/gpio.h>
#include <tactility/drivers/gpio_controller.h>
#include <tactility/drivers/pwm.h>
#include <tactility/file_ops.h>
#include <tactility/freertos/task.h>
#include <tactility/log.h>
#include <tactility/preferences.h>

#include <atomic>
#include <cstdio>

namespace celulacarga {

namespace {

constexpr auto* TAG = "CelulaCargaMotor";

constexpr int PIN_ENABLE = 2;
constexpr int PIN_DIRECTION = 3;
constexpr int PIN_CLOCK = 4;

/** Hardware polarity assumptions. If the relay or the direction opto is inverted, change these. */
constexpr bool ENABLE_ACTIVE_HIGH = true;
constexpr bool DIRECTION_UP_LEVEL = true;

constexpr uint32_t ENABLE_DELAY_MS = 30;
constexpr uint32_t TASK_STACK = 4096;
constexpr UBaseType_t TASK_PRIORITY = 3;
constexpr uint32_t MAX_MOVE_REVOLUTIONS = 1000000;
constexpr double MAX_COMMAND_PULSES = 4000000000.0;

constexpr const char* MOTOR_PROPERTIES_FILE = "motor.properties";
constexpr const char* KEY_FREQUENCY = "frequency_hz";
constexpr const char* KEY_PULSES_PER_REV = "pulses_per_rev";
constexpr const char* KEY_MM_PER_REV = "mm_per_rev_micro";
constexpr float MM_PER_REV_SCALE = 1000000.0f;
constexpr float MAX_MM_PER_REV = 1000.0f;

constexpr ledc_timer_t MOTOR_TIMER = LEDC_TIMER_1;
constexpr ledc_channel_t MOTOR_CHANNEL = LEDC_CHANNEL_1;

constexpr uint8_t CMD_IDLE = 0;
constexpr uint8_t CMD_JOG_UP = 1;
constexpr uint8_t CMD_JOG_DOWN = 2;
constexpr uint8_t CMD_MOVE_UP = 3;
constexpr uint8_t CMD_MOVE_DOWN = 4;
constexpr uint8_t CMD_EMERGENCY = 5;
constexpr uint8_t CMD_TEST_UP = 6;
constexpr uint8_t CMD_TEST_DOWN = 7;

constexpr const char* GPIO_DEVICE_NAME = "gpio0";
constexpr const char* PWM_COMPATIBLE = "espressif,esp32-pwm-ledc";
constexpr const char* PWM_DEVICE_NAME = "celulacarga_motor_pwm";

/** 8-bit covers ~305 Hz..312 kHz at 80 MHz; 18-bit covers ~0.3 Hz..305 Hz. */
ledc_timer_bit_t resolutionForFrequency(uint32_t frequencyHz) {
    return frequencyHz < 306 ? LEDC_TIMER_18_BIT : LEDC_TIMER_8_BIT;
}

uint32_t periodNsForFrequency(uint32_t frequencyHz) {
    if (frequencyHz < 1) frequencyHz = 1;
    return static_cast<uint32_t>(1000000000ULL / frequencyHz);
}

struct SaveMotorSettingsJob {
    uint32_t frequencyHz = 0;
    uint32_t pulsesPerRev = 0;
    float mmPerRev = 0.0f;
};

void saveMotorSettingsJob(void* argument) {
    auto* job = static_cast<SaveMotorSettingsJob*>(argument);

    char path[192];
    if (app_paths_get_user_data_path(APP_ID, MOTOR_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        LOG_W(TAG, "motor: could not resolve settings path");
        delete job;
        return;
    }

    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) {
        LOG_W(TAG, "motor: could not open settings");
        delete job;
        return;
    }

    preferences_put_int32(preferences, KEY_FREQUENCY, static_cast<int32_t>(job->frequencyHz));
    preferences_put_int32(preferences, KEY_PULSES_PER_REV, static_cast<int32_t>(job->pulsesPerRev));
    preferences_put_int32(preferences, KEY_MM_PER_REV,
                          static_cast<int32_t>(job->mmPerRev * MM_PER_REV_SCALE + 0.5f));
    preferences_close(preferences);
    delete job;
}

} // namespace

struct MotorController::Impl {
    Device* gpio = nullptr;
    GpioDescriptor* enablePin = nullptr;
    GpioDescriptor* directionPin = nullptr;
    Device pwmDevice {};
    Esp32PwmLedcConfig pwmConfig {};
    bool pwmReady = false;
    /** True while the 50% pulse train is being emitted; false keeps the LEDC pin at 0%. */
    bool pulseOutputOn = false;

    TaskHandle_t task = nullptr;
    std::atomic<bool> stopRequested { false };
    std::atomic<bool> taskFinished { false };
    std::atomic<bool> started { false };

    std::atomic<uint32_t> frequencyHz { MotorController::DEFAULT_FREQUENCY_HZ };
    std::atomic<uint32_t> pulsesPerRev { MotorController::DEFAULT_PULSES_PER_REV };
    std::atomic<int32_t> mmPerRevMicro { 0 };
    std::atomic<bool> frequencyDirty { false };

    std::atomic<uint8_t> commandType { CMD_IDLE };
    std::atomic<uint32_t> commandRevision { 0 };
    std::atomic<uint32_t> commandPulses { 0 };
    /** Revolutions counted since the current test motion started. */
    std::atomic<float> testRevolutions { 0.0f };
    std::atomic<uint8_t> state { static_cast<uint8_t>(MotorState::Idle) };
    std::atomic<uint8_t> direction { static_cast<uint8_t>(MotorDirection::Up) };

    bool initHardware();
    void deinitHardware();
    void loadSettings();
    void setEnable(bool enabled);
    void setDirectionPin(MotorDirection dir);
    bool applyFrequency();
    bool setPulseOutput(bool on);
    void stopOutput();
    void run();
};

bool MotorController::Impl::initHardware() {
    if (pwmReady) return true;

    if (gpio == nullptr && device_get_by_name(GPIO_DEVICE_NAME, &gpio) != ERROR_NONE) {
        LOG_W(TAG, "gpio0 not found");
        return false;
    }

    if (enablePin == nullptr) {
        enablePin = gpio_descriptor_acquire(gpio, PIN_ENABLE, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
    }
    if (directionPin == nullptr) {
        directionPin = gpio_descriptor_acquire(gpio, PIN_DIRECTION, GPIO_FLAG_DIRECTION_OUTPUT, GPIO_OWNER_GPIO);
    }
    if (enablePin == nullptr || directionPin == nullptr) {
        LOG_W(TAG, "failed to acquire motor GPIOs %d/%d", PIN_ENABLE, PIN_DIRECTION);
        if (enablePin != nullptr) { gpio_descriptor_release(enablePin); enablePin = nullptr; }
        if (directionPin != nullptr) { gpio_descriptor_release(directionPin); directionPin = nullptr; }
        if (gpio != nullptr) { device_put(gpio); gpio = nullptr; }
        return false;
    }

    setDirectionPin(MotorDirection::Up);
    setEnable(false);

    pwmConfig.pin = GpioPinSpec { gpio, static_cast<gpio_pin_t>(PIN_CLOCK), GPIO_FLAG_NONE };
    pwmConfig.period_ns = periodNsForFrequency(frequencyHz.load());
    pwmConfig.duty_ns = 0;
    pwmConfig.inverted = false;
    pwmConfig.duty_resolution = resolutionForFrequency(frequencyHz.load());
    pwmConfig.ledc_timer = MOTOR_TIMER;
    pwmConfig.ledc_channel = MOTOR_CHANNEL;

    pwmDevice.name = PWM_DEVICE_NAME;
    pwmDevice.config = &pwmConfig;
    pwmDevice.parent = nullptr;
    pwmDevice.flags = 0;
    pwmDevice.internal = nullptr;

    if (device_construct_add_start(&pwmDevice, PWM_COMPATIBLE) != ERROR_NONE) {
        LOG_W(TAG, "could not create motor PWM device");
        setEnable(false);
        gpio_descriptor_release(enablePin);
        enablePin = nullptr;
        gpio_descriptor_release(directionPin);
        directionPin = nullptr;
        device_put(gpio);
        gpio = nullptr;
        return false;
    }
    pwmReady = true;
    pulseOutputOn = false;

    if (!applyFrequency()) {
        deinitHardware();
        return false;
    }

    // Enable the LEDC channel once for the lifetime of the app. Its pin is reserved by the
    // firmware's PWM driver; enabling/disabling the channel on every jog made the driver reserve
    // GPIO4 again and print "GPIO 4 is not usable". Stopping is done by setting duty to 0%.
    if (pwm_enable(&pwmDevice) != ERROR_NONE) {
        deinitHardware();
        return false;
    }

    LOG_I(TAG, "motor ready: ENABLE=GPIO%d, DIR=GPIO%d, CLK=GPIO%d, PWM %u Hz",
          PIN_ENABLE, PIN_DIRECTION, PIN_CLOCK, static_cast<unsigned>(frequencyHz.load()));
    return true;
}

void MotorController::Impl::deinitHardware() {
    if (pwmReady) {
        pwm_disable(&pwmDevice);
        device_stop(&pwmDevice);
        device_remove(&pwmDevice);
        device_destruct(&pwmDevice);
        pwmReady = false;
    }

    if (enablePin != nullptr) {
        gpio_descriptor_release(enablePin);
        enablePin = nullptr;
    }
    if (directionPin != nullptr) {
        gpio_descriptor_release(directionPin);
        directionPin = nullptr;
    }
    if (gpio != nullptr) {
        device_put(gpio);
        gpio = nullptr;
    }
}

void MotorController::Impl::loadSettings() {
    char path[192];
    if (app_paths_get_user_data_path(APP_ID, MOTOR_PROPERTIES_FILE, path, sizeof(path)) != ERROR_NONE) {
        return;
    }
    Preferences* preferences = preferences_open(path);
    if (preferences == nullptr) return;

    int32_t storedFrequency = 0;
    int32_t storedPulses = 0;
    int32_t storedMm = 0;
    if (preferences_opt_int32(preferences, KEY_FREQUENCY, &storedFrequency) &&
        storedFrequency >= static_cast<int32_t>(MotorController::MIN_FREQUENCY_HZ) &&
        storedFrequency <= static_cast<int32_t>(MotorController::MAX_FREQUENCY_HZ)) {
        frequencyHz.store(static_cast<uint32_t>(storedFrequency));
    }
    if (preferences_opt_int32(preferences, KEY_PULSES_PER_REV, &storedPulses) &&
        storedPulses >= 1 && storedPulses <= 1000000) {
        pulsesPerRev.store(static_cast<uint32_t>(storedPulses));
    }
    if (preferences_opt_int32(preferences, KEY_MM_PER_REV, &storedMm) && storedMm >= 0) {
        const float mm = static_cast<float>(storedMm) / MM_PER_REV_SCALE;
        if (mm <= MAX_MM_PER_REV) {
            mmPerRevMicro.store(storedMm);
        }
    }
    preferences_close(preferences);
}

void MotorController::Impl::setEnable(bool enabled) {
    if (enablePin == nullptr) return;
    const bool level = ENABLE_ACTIVE_HIGH ? enabled : !enabled;
    gpio_descriptor_set_level(enablePin, level);
}

void MotorController::Impl::setDirectionPin(MotorDirection dir) {
    if (directionPin == nullptr) return;
    const bool up = (dir == MotorDirection::Up);
    const bool level = DIRECTION_UP_LEVEL ? up : !up;
    gpio_descriptor_set_level(directionPin, level);
    direction.store(static_cast<uint8_t>(dir));
}

bool MotorController::Impl::applyFrequency() {
    if (!pwmReady) return false;
    uint32_t hz = frequencyHz.load();
    if (hz < MotorController::MIN_FREQUENCY_HZ) hz = MotorController::MIN_FREQUENCY_HZ;
    if (hz > MotorController::MAX_FREQUENCY_HZ) hz = MotorController::MAX_FREQUENCY_HZ;

    const uint32_t period = periodNsForFrequency(hz);
    const uint32_t duty = pulseOutputOn ? period / 2 : 0;
    pwmConfig.duty_resolution = resolutionForFrequency(hz);
    pwmConfig.period_ns = period;
    pwmConfig.duty_ns = duty;

    if (pwm_set_period(&pwmDevice, period) != ERROR_NONE) {
        LOG_W(TAG, "could not set PWM period for %u Hz", static_cast<unsigned>(hz));
        return false;
    }
    if (pwm_set_duty(&pwmDevice, duty) != ERROR_NONE) {
        LOG_W(TAG, "could not set PWM duty for %u Hz", static_cast<unsigned>(hz));
        return false;
    }
    return true;
}

bool MotorController::Impl::setPulseOutput(bool on) {
    if (!pwmReady) return false;
    pulseOutputOn = on;
    const uint32_t duty = on ? pwmConfig.period_ns / 2 : 0;
    pwmConfig.duty_ns = duty;
    if (pwm_set_duty(&pwmDevice, duty) != ERROR_NONE) {
        LOG_W(TAG, "could not %s pulse output", on ? "start" : "stop");
        return false;
    }
    return true;
}

void MotorController::Impl::stopOutput() {
    if (!pwmReady) return;
    setPulseOutput(false);
    setEnable(false);
}

void MotorController::Impl::run() {
    uint32_t processedRevision = 0;
    uint8_t phase = 0; // 0 stopped, 1 waiting for relay/brake, 2 running pulses
    uint8_t activeType = CMD_IDLE;
    uint32_t targetPulses = 0;
    double accumulatedPulses = 0.0;
    double testPulses = 0.0;
    TickType_t lastTick = xTaskGetTickCount();
    TickType_t enableAtTick = 0;

    while (!stopRequested.load()) {
        vTaskDelay(pdMS_TO_TICKS(1));

        const TickType_t now = xTaskGetTickCount();
        const uint32_t dtMs = static_cast<uint32_t>(
            static_cast<uint64_t>(now - lastTick) * 1000ULL / configTICK_RATE_HZ);
        lastTick = now;

        const uint32_t revision = commandRevision.load();
        bool startedThisTick = false;

        if (revision != processedRevision) {
            processedRevision = revision;
            const uint8_t command = commandType.load();

            stopOutput();
            phase = 0;
            activeType = CMD_IDLE;
            targetPulses = 0;
            accumulatedPulses = 0.0;

            if (command == CMD_EMERGENCY) {
                state.store(static_cast<uint8_t>(MotorState::Emergency));
                continue;
            }
            if (command == CMD_IDLE) {
                state.store(static_cast<uint8_t>(MotorState::Idle));
                continue;
            }

            const bool isMove = (command == CMD_MOVE_UP || command == CMD_MOVE_DOWN);
            const bool isTest = (command == CMD_TEST_UP || command == CMD_TEST_DOWN);
            const bool isUp = (command == CMD_JOG_UP || command == CMD_MOVE_UP || command == CMD_TEST_UP);
            if (!isUp && command != CMD_JOG_DOWN && command != CMD_MOVE_DOWN && command != CMD_TEST_DOWN) {
                state.store(static_cast<uint8_t>(MotorState::Error));
                continue;
            }

            if (isTest) {
                testPulses = 0.0;
                testRevolutions.store(0.0f);
            }

            activeType = command;
            setDirectionPin(isUp ? MotorDirection::Up : MotorDirection::Down);
            setEnable(true);
            enableAtTick = now + pdMS_TO_TICKS(ENABLE_DELAY_MS);
            phase = 1;
            state.store(static_cast<uint8_t>((isMove || isTest) ? MotorState::Moving : MotorState::Jogging));

            if (isMove) {
                targetPulses = commandPulses.load();
                if (targetPulses == 0) {
                    stopOutput();
                    phase = 0;
                    activeType = CMD_IDLE;
                    state.store(static_cast<uint8_t>(MotorState::Idle));
                }
            }
            continue;
        }

        if (phase == 1 && now >= enableAtTick) {
            frequencyDirty.store(false);
            if (!applyFrequency() || !setPulseOutput(true)) {
                stopOutput();
                phase = 0;
                activeType = CMD_IDLE;
                state.store(static_cast<uint8_t>(MotorState::Error));
                continue;
            }
            phase = 2;
            accumulatedPulses = 0.0;
            startedThisTick = true;
        }

        if (phase == 2) {
            if (frequencyDirty.exchange(false)) {
                if (!applyFrequency()) {
                    stopOutput();
                    phase = 0;
                    activeType = CMD_IDLE;
                    state.store(static_cast<uint8_t>(MotorState::Error));
                    continue;
                }
            }

            const bool isMove = (activeType == CMD_MOVE_UP || activeType == CMD_MOVE_DOWN);
            if (isMove && !startedThisTick) {
                accumulatedPulses +=
                    static_cast<double>(frequencyHz.load()) * static_cast<double>(dtMs) / 1000.0;
                if (accumulatedPulses >= static_cast<double>(targetPulses)) {
                    stopOutput();
                    phase = 0;
                    activeType = CMD_IDLE;
                    commandType.store(CMD_IDLE);
                    state.store(static_cast<uint8_t>(MotorState::Idle));
                }
            }

            const bool isTest = (activeType == CMD_TEST_UP || activeType == CMD_TEST_DOWN);
            if (isTest && !startedThisTick) {
                testPulses += static_cast<double>(frequencyHz.load()) * static_cast<double>(dtMs) / 1000.0;
                const uint32_t ppr = pulsesPerRev.load();
                if (ppr > 0) {
                    testRevolutions.store(static_cast<float>(testPulses / static_cast<double>(ppr)));
                }
            }
        }
    }

    stopOutput();
    taskFinished.store(true);
}

MotorController::MotorController() {
    impl_ = new Impl;
}

MotorController::~MotorController() {
    end();
    delete impl_;
    impl_ = nullptr;
}

bool MotorController::begin() {
    if (impl_ == nullptr) return false;
    if (impl_->started.load()) return true;

    impl_->loadSettings();
    if (!impl_->initHardware()) {
        impl_->state.store(static_cast<uint8_t>(MotorState::Error));
        return false;
    }

    impl_->stopRequested.store(false);
    impl_->taskFinished.store(false);
    impl_->commandType.store(CMD_IDLE);
    impl_->commandRevision.fetch_add(1);
    impl_->state.store(static_cast<uint8_t>(MotorState::Idle));

    if (xTaskCreate(taskMain, "celula_motor", TASK_STACK, this, TASK_PRIORITY, &impl_->task) != pdPASS) {
        LOG_E(TAG, "failed to create motor task");
        impl_->state.store(static_cast<uint8_t>(MotorState::Error));
        impl_->deinitHardware();
        impl_->task = nullptr;
        return false;
    }

    impl_->started.store(true);
    return true;
}

void MotorController::end() {
    if (impl_ == nullptr) return;
    impl_->stopRequested.store(true);

    if (impl_->task != nullptr) {
        for (int i = 0; i < 1000 && !impl_->taskFinished.load(); i++) {
            vTaskDelay(pdMS_TO_TICKS(1));
        }
        if (!impl_->taskFinished.load()) {
            vTaskDelete(impl_->task);
        }
        impl_->task = nullptr;
    }

    impl_->stopOutput();
    impl_->deinitHardware();
    impl_->started.store(false);
}

bool MotorController::isReady() const {
    return impl_ != nullptr && impl_->started.load();
}

void MotorController::setFrequencyHz(uint32_t hz) {
    if (impl_ == nullptr) return;
    if (hz < MIN_FREQUENCY_HZ) hz = MIN_FREQUENCY_HZ;
    if (hz > MAX_FREQUENCY_HZ) hz = MAX_FREQUENCY_HZ;
    if (impl_->frequencyHz.exchange(hz) != hz) {
        impl_->frequencyDirty.store(true);
    }
}

uint32_t MotorController::frequencyHz() const {
    return impl_ != nullptr ? impl_->frequencyHz.load() : DEFAULT_FREQUENCY_HZ;
}

void MotorController::setPulsesPerRev(uint32_t pulsesPerRev) {
    if (impl_ == nullptr) return;
    if (pulsesPerRev < 1) pulsesPerRev = 1;
    if (pulsesPerRev > 1000000) pulsesPerRev = 1000000;
    impl_->pulsesPerRev.store(pulsesPerRev);
}

uint32_t MotorController::pulsesPerRev() const {
    return impl_ != nullptr ? impl_->pulsesPerRev.load() : DEFAULT_PULSES_PER_REV;
}

void MotorController::setMmPerRev(float mmPerRev) {
    if (impl_ == nullptr) return;
    if (mmPerRev < 0.0f) mmPerRev = 0.0f;
    if (mmPerRev > MAX_MM_PER_REV) mmPerRev = MAX_MM_PER_REV;
    impl_->mmPerRevMicro.store(static_cast<int32_t>(mmPerRev * MM_PER_REV_SCALE + 0.5f));
}

float MotorController::mmPerRev() const {
    return impl_ != nullptr ? static_cast<float>(impl_->mmPerRevMicro.load()) / MM_PER_REV_SCALE : 0.0f;
}

float MotorController::rpmFor(uint32_t frequencyHz, uint32_t pulsesPerRev) {
    if (pulsesPerRev == 0) return 0.0f;
    return static_cast<float>(frequencyHz) * 60.0f / static_cast<float>(pulsesPerRev);
}

float MotorController::currentRpm() const {
    return rpmFor(frequencyHz(), pulsesPerRev());
}

bool MotorController::saveSettings() {
    if (impl_ == nullptr) return false;
    auto* job = new SaveMotorSettingsJob;
    if (job == nullptr) return false;
    job->frequencyHz = impl_->frequencyHz.load();
    job->pulsesPerRev = impl_->pulsesPerRev.load();
    job->mmPerRev = mmPerRev();
    if (file_ops_queue(saveMotorSettingsJob, job, nullptr) != ERROR_NONE) {
        LOG_E(TAG, "motor: failed to queue settings save");
        delete job;
        return false;
    }
    return true;
}

void MotorController::jogStart(MotorDirection direction) {
    if (!isReady()) return;
    saveSettings();
    impl_->commandPulses.store(0);
    impl_->commandType.store(direction == MotorDirection::Up ? CMD_JOG_UP : CMD_JOG_DOWN);
    impl_->commandRevision.fetch_add(1);
}

void MotorController::jogStop() {
    if (!isReady()) return;
    impl_->commandType.store(CMD_IDLE);
    impl_->commandRevision.fetch_add(1);
}

bool MotorController::startTestMotion(MotorDirection direction) {
    if (!isReady()) return false;
    impl_->testRevolutions.store(0.0f);
    impl_->commandPulses.store(0);
    impl_->commandType.store(direction == MotorDirection::Up ? CMD_TEST_UP : CMD_TEST_DOWN);
    impl_->commandRevision.fetch_add(1);
    return true;
}

float MotorController::testDisplacementMm() const {
    if (impl_ == nullptr || !impl_->started.load()) return 0.0f;
    return impl_->testRevolutions.load() * mmPerRev();
}

bool MotorController::moveRevolutions(MotorDirection direction, float revolutions) {
    if (!isReady()) return false;
    if (revolutions <= 0.0f || revolutions > MAX_MOVE_REVOLUTIONS) return false;

    const double pulses = static_cast<double>(revolutions) * static_cast<double>(pulsesPerRev());
    if (pulses < 1.0 || pulses > MAX_COMMAND_PULSES) return false;

    saveSettings();
    impl_->commandPulses.store(static_cast<uint32_t>(pulses + 0.5));
    impl_->commandType.store(direction == MotorDirection::Up ? CMD_MOVE_UP : CMD_MOVE_DOWN);
    impl_->commandRevision.fetch_add(1);
    return true;
}

void MotorController::stop() {
    if (!isReady()) return;
    impl_->commandType.store(CMD_IDLE);
    impl_->commandRevision.fetch_add(1);
}

void MotorController::emergencyStop() {
    if (!isReady()) return;
    impl_->commandType.store(CMD_EMERGENCY);
    impl_->commandRevision.fetch_add(1);
}

MotorState MotorController::state() const {
    if (impl_ == nullptr) return MotorState::Error;
    return static_cast<MotorState>(impl_->state.load());
}

MotorDirection MotorController::direction() const {
    if (impl_ == nullptr) return MotorDirection::Up;
    return static_cast<MotorDirection>(impl_->direction.load());
}

bool MotorController::isActive() const {
    const MotorState current = state();
    return current == MotorState::Jogging || current == MotorState::Moving;
}

void MotorController::taskMain(void* argument) {
    auto* self = static_cast<MotorController*>(argument);
    if (self != nullptr && self->impl_ != nullptr) {
        self->impl_->run();
    }
    vTaskDelete(nullptr);
}

} // namespace celulacarga
