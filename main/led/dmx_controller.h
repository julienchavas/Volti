#pragma once

#include <cstddef>
#include <cstdint>

#include "led/dmx_types.h"
#include "led/led_effects.h"
#include "led/led_types.h"

namespace a2dp_dsp {

class DmxController {
public:
    DmxController() = default;
    ~DmxController() = default;

    void markEarly();
    void setConfig(const DmxConfig& cfg);
    void triggerFlash(uint16_t duration_ms, bool hold);
    void stopFlash();
    bool isFlashActive() const;
    bool setChannelOverride(uint16_t ch, uint8_t val);
    void clearChannelOverrides();
    bool isEnabled() const;

    /// Called from LedCtrl task on Core 0. Lazily installs UART when enabled.
    void tickAndTransmit(const LedConfig& led_cfg,
                         const LedRenderContext& ctx,
                         const uint8_t* led_grb,
                         size_t led_count,
                         uint32_t dt_ms);
};

} // namespace a2dp_dsp
