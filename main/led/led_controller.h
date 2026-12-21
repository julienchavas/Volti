#pragma once

#include <cstdint>

#include "led/led_effects.h"
#include "led/led_types.h"

namespace a2dp_dsp {

class DmxController;

class LedController {
public:
    using StateGetterFn = LedRenderContext (*)(void* ctx);

    LedController() = default;
    ~LedController() = default;

    bool begin(const LedConfig& initial_cfg, StateGetterFn getter, void* ctx, DmxController* dmx = nullptr);
    void setConfig(const LedConfig& cfg);
    void triggerStatusOverlay(uint8_t r, uint8_t g, uint8_t b, uint16_t duration_ms = 1100);
    void triggerBatteryOverlay(uint8_t pct, uint8_t style = 0U, uint16_t duration_ms = 2500U);
    void wake();
    bool isRunning() const;

private:
    bool running_ = false;
};

} // namespace a2dp_dsp
