#include "control/pot_controller.h"
#include "board_config.h"
#include "params/dsp_params.h"

#define POT_HAS_SOURCE_BTN (A2DP_DSP_ENABLE_SOURCE_BTN && (BOARD_SOURCE_BTN_GPIO >= 0))

#if A2DP_DSP_ENABLE_POTS || POT_HAS_SOURCE_BTN

#include <cmath>

#if A2DP_DSP_ENABLE_POTS
#include "control/adc1_shared.h"
#include "esp_adc/adc_oneshot.h"
#endif
#if POT_HAS_SOURCE_BTN
#include "driver/gpio.h"
#endif
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace a2dp_dsp {

namespace {

const char* TAG = "POT_CTRL";

#if A2DP_DSP_ENABLE_POTS
struct PotBinding {
    adc_unit_t unit;
    adc_channel_t channel;
    ParamId param_id;
    bool center_detent;
    float filtered_norm;
    float last_applied_norm;
    bool initialized;
    bool locked;
};

float mapPotValue(const ParamDesc& desc, float norm, bool center_detent) {
    if (center_detent) {
        // Center detent deadzone around 50% -> exact 0.0 dB flat
        if (norm >= 0.47f && norm <= 0.53f) {
            return 0.0f;
        }
        if (norm < 0.47f) {
            const float t = norm / 0.47f;
            return desc.min_val + t * (0.0f - desc.min_val);
        }
        const float t = (norm - 0.53f) / 0.47f;
        return t * desc.max_val;
    }

    // Endpoint snap for Master Volume (clean mute at 0%, full scale at 100%)
    if (norm <= 0.015f) return desc.min_val;
    if (norm >= 0.985f) return desc.max_val;
    const float t = (norm - 0.015f) / 0.97f;
    return desc.min_val + t * (desc.max_val - desc.min_val);
}
#endif

} // namespace

PotController::PotController(ParameterManager& params) : params_(params) {}

bool PotController::begin() {
    // Pin ADC polling to Core 1 so rtc_spinlock does not contend with Bluedroid on Core 0
    BaseType_t ok = xTaskCreatePinnedToCore(
        taskEntry, "PotBtnCtrl", 3072, this, tskIDLE_PRIORITY + 1, nullptr, BOARD_AUDIO_DSP_TASK_CORE);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "Failed to start PotBtnCtrl task");
        return false;
    }
    return true;
}

void PotController::taskEntry(void* arg) {
    static_cast<PotController*>(arg)->taskLoop();
}

void PotController::taskLoop() {
#if POT_HAS_SOURCE_BTN
    gpio_config_t btn_cfg = {};
    btn_cfg.pin_bit_mask = (1ULL << BOARD_SOURCE_BTN_GPIO);
    btn_cfg.mode = GPIO_MODE_INPUT;
    btn_cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    btn_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    btn_cfg.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&btn_cfg);

    int prev_btn_level = 1;
    uint8_t btn_stable_ticks = 0;
    bool btn_armed = true;
#endif

#if A2DP_DSP_ENABLE_POTS
    PotBinding bindings[] = {
        {BOARD_POT_EQ_BASS_UNIT,   BOARD_POT_CH_EQ_BASS,   ParamId::EqBass,   true, 0.0f, 0.0f, false, true},
        {BOARD_POT_EQ_MID_UNIT,    BOARD_POT_CH_EQ_MID,    ParamId::EqMid,    true, 0.0f, 0.0f, false, true},
        {BOARD_POT_EQ_TREBLE_UNIT, BOARD_POT_CH_EQ_TREBLE, ParamId::EqTreble, true, 0.0f, 0.0f, false, true},
#if A2DP_DSP_ENABLE_MASTER_VOL_POT
        {BOARD_POT_MASTER_VOL_UNIT, BOARD_POT_CH_MASTER_VOL, ParamId::MasterVol, false, 0.0f, 0.0f, false, true},
#endif
    };

    bool need_unit1 = false;
    bool need_unit2 = false;
    for (const auto& b : bindings) {
        if (b.unit == ADC_UNIT_1) need_unit1 = true;
        else if (b.unit == ADC_UNIT_2) need_unit2 = true;
    }

    bool adc1_ready = false;
    adc_oneshot_unit_handle_t adc2_handle = nullptr;

    auto initUnit = [](adc_unit_t unit, adc_oneshot_unit_handle_t& out) {
        adc_oneshot_unit_init_cfg_t init_cfg = {};
        init_cfg.unit_id = unit;
        init_cfg.clk_src = ADC_RTC_CLK_SRC_DEFAULT;
        init_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
        if (adc_oneshot_new_unit(&init_cfg, &out) != ESP_OK) {
            ESP_LOGW(TAG, "adc_oneshot_new_unit(%d) failed", static_cast<int>(unit));
            out = nullptr;
        }
    };
    if (need_unit1) adc1_ready = adc1_shared::ensureUnit();
    if (need_unit2) initUnit(ADC_UNIT_2, adc2_handle);

    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.atten = ADC_ATTEN_DB_12;
    chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;

    for (auto& b : bindings) {
        if (b.unit == ADC_UNIT_1) {
            if (adc1_ready) {
                adc1_shared::configChannel(b.channel, ADC_ATTEN_DB_12);
            }
        } else if (adc2_handle) {
            ESP_ERROR_CHECK_WITHOUT_ABORT(adc_oneshot_config_channel(adc2_handle, b.channel, &chan_cfg));
        }
    }
    const bool any_adc_ok = adc1_ready || (adc2_handle != nullptr);

    const ParamDesc* descs = ParameterManager::descriptors();
    bool was_enabled = params_.isPotsEnabled();
#endif

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(60)); // ~16.7 Hz polling (gentle on ADC + BT)

#if POT_HAS_SOURCE_BTN
        const int lvl = gpio_get_level(static_cast<gpio_num_t>(BOARD_SOURCE_BTN_GPIO));
        if (lvl == prev_btn_level) {
            if (btn_stable_ticks < 10) ++btn_stable_ticks;
        } else {
            btn_stable_ticks = 0;
            prev_btn_level = lvl;
        }
        // Active-LOW debounced press (>= 2 ticks = ~120 ms)
        if (btn_stable_ticks >= 2) {
            if (lvl == 0 && btn_armed) {
                btn_armed = false;
                AudioSourceMode next = params_.cycleSourceMode(true);
                ESP_LOGI(TAG, "Source button -> %s", ParameterManager::sourceModeToStr(next));
            } else if (lvl == 1) {
                btn_armed = true;
            }
        }
#endif

#if A2DP_DSP_ENABLE_POTS
        if (!any_adc_ok) continue;

        const bool enabled = params_.isPotsEnabled();
        if (!enabled) {
            if (was_enabled) {
                for (auto& b : bindings) b.locked = true;
            }
            was_enabled = false;
            continue;
        }
        if (!was_enabled && enabled) {
            for (auto& b : bindings) b.initialized = false;
            was_enabled = true;
        }

        for (auto& b : bindings) {
            int raw = 0;
            bool read_ok = false;
            if (b.unit == ADC_UNIT_1) {
                if (!adc1_ready) continue;
                read_ok = adc1_shared::readRaw(b.channel, raw);
            } else {
                if (!adc2_handle) continue;
                read_ok = (adc_oneshot_read(adc2_handle, b.channel, &raw) == ESP_OK);
            }
            if (!read_ok) {
                continue;
            }
            float norm = static_cast<float>(raw) / 4095.0f;
            if (norm < 0.0f) norm = 0.0f;
            if (norm > 1.0f) norm = 1.0f;

            if (!b.initialized) {
                b.filtered_norm = norm;
                b.last_applied_norm = norm;
                b.initialized = true;
                b.locked = true; // Wait for intentional knob movement before overriding NVS/preset
                continue;
            }

            // EMA smoothing reduces ADC noise
            b.filtered_norm = 0.75f * b.filtered_norm + 0.25f * norm;

            const float delta = fabsf(b.filtered_norm - b.last_applied_norm);
            const float threshold = b.locked ? 0.03f : 0.01f;
            if (delta >= threshold) {
                b.locked = false;
                b.last_applied_norm = b.filtered_norm;

                const ParamDesc& d = descs[static_cast<size_t>(b.param_id)];
                const float mapped = mapPotValue(d, b.filtered_norm, b.center_detent);
                params_.set(b.param_id, mapped, true);
            }
        }
#endif
    }
}

} // namespace a2dp_dsp

#else // !(A2DP_DSP_ENABLE_POTS || A2DP_DSP_ENABLE_SOURCE_BTN)

namespace a2dp_dsp {
PotController::PotController(ParameterManager& params) : params_(params) {}
bool PotController::begin() { return true; }
} // namespace a2dp_dsp

#endif
