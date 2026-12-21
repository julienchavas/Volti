#pragma once

#include <atomic>

#include "control/battery_types.h"

namespace a2dp_dsp {

/**
 * Soft-latch power button, high-side amplifier switch, and battery voltage monitor (Volti Core).
 */
class PowerController {
public:
    using ShutdownFn      = void (*)(void* ctx);
    using ShortPressFn    = void (*)(void* ctx);
    using BatteryChangeFn = void (*)(const BatteryState& st, void* ctx);

    void latchEarly();
    bool begin(ShutdownFn shutdown_cb, void* ctx,
               ShortPressFn short_press_cb = nullptr, void* short_ctx = nullptr);

    void setAmpEnabled(bool en);
    bool isAmpEnabled() const { return amp_enabled_.load(); }
    bool isButtonPressed() const;
    bool isVinPresent() const;

    void setBatteryConfig(const BatteryConfig& cfg);
    void setBatteryChangeCallback(BatteryChangeFn fn, void* ctx);
    BatteryState batteryState() const;

    void requestShutdown();

private:
    enum class State { Off, Starting, Running, ShuttingDown };
    static void taskEntry(void* arg);
    void taskLoop();

    ShutdownFn shutdown_cb_ = nullptr;
    void* shutdown_ctx_ = nullptr;
    ShortPressFn short_press_cb_ = nullptr;
    void* short_press_ctx_ = nullptr;
    BatteryChangeFn bat_change_cb_ = nullptr;
    void* bat_change_ctx_ = nullptr;

    std::atomic<State> state_{State::Off};
    std::atomic<bool> amp_enabled_{false};
    std::atomic<bool> vin_present_{true};

    BatteryConfig bat_cfg_ = {};
    bool bat_cfg_dirty_ = true;
    BatteryState bat_state_ = {};
    BatteryEstimator estimator_;

    void* task_handle_ = nullptr;
};

} // namespace a2dp_dsp
