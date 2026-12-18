#pragma once

#include <atomic>

namespace a2dp_dsp {

/**
 * Soft-latch power button and high-side amplifier switch (Volti Core).
 */
class PowerController {
public:
    using ShutdownFn = void (*)(void* ctx);

    void latchEarly();
    bool begin(ShutdownFn shutdown_cb, void* ctx);

    void setAmpEnabled(bool en);
    bool isAmpEnabled() const { return amp_enabled_.load(); }
    bool isButtonPressed() const;
    bool isVinPresent() const;

    void requestShutdown();

private:
    enum class State { Off, Starting, Running, ShuttingDown };
    static void taskEntry(void* arg);
    void taskLoop();

    ShutdownFn shutdown_cb_ = nullptr;
    void* shutdown_ctx_ = nullptr;
    std::atomic<State> state_{State::Off};
    std::atomic<bool> amp_enabled_{false};
    void* task_handle_ = nullptr;
};

} // namespace a2dp_dsp
