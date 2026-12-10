#pragma once

namespace a2dp_dsp {

/**
 * @brief Soft-latch PC power button & high-side amplifier power switch controller (Volti V2).
 *
 * When A2DP_DSP_ENABLE_POWER_CTRL == 0 (Volti V1 Proto), all methods are clean no-ops.
 */
class PowerController {
public:
    using ShutdownFn = void (*)(void* ctx);

    /**
     * @brief Must be called as early as possible in app_main() before NVS/BT init.
     * Latches PWR_HOLD HIGH, forces AMP_EN LOW (anti-ploc), and configures PWR_BTN_SENSE.
     */
    void latchEarly();

    /**
     * @brief Waits BOARD_AMP_UNMUTE_DELAY_MS, enables the amplifier, and starts the
     * long-press (BOARD_PWR_OFF_HOLD_MS) shutdown monitor task on Core 0.
     */
    bool begin(ShutdownFn shutdown_cb, void* ctx);

    void setAmpEnabled(bool en);
    bool isAmpEnabled() const { return amp_enabled_; }
    bool isButtonPressed() const;

    /**
     * @brief Runs shutdown sequence: callback (save NVS + mute), AMP_EN LOW, delay, PWR_HOLD LOW.
     */
    void requestShutdown();

private:
    static void taskEntry(void* arg);
    void taskLoop();

    ShutdownFn shutdown_cb_ = nullptr;
    void* shutdown_ctx_ = nullptr;
    bool latched_ = false;
    bool amp_enabled_ = false;
    bool shutting_down_ = false;
    void* task_handle_ = nullptr;
};

} // namespace a2dp_dsp
