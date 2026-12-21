#include "control/adc1_shared.h"

#include <algorithm>
#include <climits>

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace a2dp_dsp::adc1_shared {

namespace {

const char* TAG = "ADC1_SHARED";

portMUX_TYPE s_init_mux = portMUX_INITIALIZER_UNLOCKED;
SemaphoreHandle_t s_mutex = nullptr;
adc_oneshot_unit_handle_t s_unit = nullptr;
adc_cali_handle_t s_cali = nullptr;
bool s_cali_ready = false;

SemaphoreHandle_t getMutex() {
    if (s_mutex != nullptr) {
        return s_mutex;
    }
    SemaphoreHandle_t created = xSemaphoreCreateMutex();
    if (!created) {
        return nullptr;
    }
    bool discard = false;
    taskENTER_CRITICAL(&s_init_mux);
    if (s_mutex == nullptr) {
        s_mutex = created;
    } else {
        discard = true;
    }
    taskEXIT_CRITICAL(&s_init_mux);
    if (discard) {
        vSemaphoreDelete(created);
    }
    return s_mutex;
}

void initCaliLocked() {
    if (s_cali_ready) return;

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_cfg = {};
    cali_cfg.unit_id = ADC_UNIT_1;
    cali_cfg.atten = ADC_ATTEN_DB_12;
    cali_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali) == ESP_OK) {
        s_cali_ready = true;
        ESP_LOGI(TAG, "ADC1 calibration enabled (curve fitting)");
        return;
    }
#elif ADC_CALI_SCHEME_LINE_FITTING_SUPPORTED
    adc_cali_line_fitting_config_t cali_cfg = {};
    cali_cfg.unit_id = ADC_UNIT_1;
    cali_cfg.atten = ADC_ATTEN_DB_12;
    cali_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_line_fitting(&cali_cfg, &s_cali) == ESP_OK) {
        s_cali_ready = true;
        ESP_LOGI(TAG, "ADC1 calibration enabled (line fitting)");
        return;
    }
#endif
    ESP_LOGW(TAG, "ADC1 calibration unavailable; using linear fallback");
}

bool ensureUnitLocked() {
    if (s_unit != nullptr) {
        return true;
    }
    adc_oneshot_unit_init_cfg_t init_cfg = {};
    init_cfg.unit_id = ADC_UNIT_1;
    init_cfg.clk_src = ADC_RTC_CLK_SRC_DEFAULT;
    init_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;
    const esp_err_t err = adc_oneshot_new_unit(&init_cfg, &s_unit);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "adc_oneshot_new_unit(ADC_UNIT_1) failed: %s", esp_err_to_name(err));
        s_unit = nullptr;
        return false;
    }
    initCaliLocked();
    return true;
}

} // namespace

bool ensureUnit() {
    SemaphoreHandle_t mtx = getMutex();
    if (!mtx || xSemaphoreTake(mtx, portMAX_DELAY) != pdTRUE) {
        return false;
    }
    const bool ok = ensureUnitLocked();
    xSemaphoreGive(mtx);
    return ok;
}

bool configChannel(adc_channel_t ch, adc_atten_t atten) {
    SemaphoreHandle_t mtx = getMutex();
    if (!mtx || xSemaphoreTake(mtx, portMAX_DELAY) != pdTRUE) {
        return false;
    }
    bool ok = ensureUnitLocked();
    if (ok) {
        adc_oneshot_chan_cfg_t chan_cfg = {};
        chan_cfg.atten = atten;
        chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
        const esp_err_t err = adc_oneshot_config_channel(s_unit, ch, &chan_cfg);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "adc_oneshot_config_channel(ch=%d) failed: %s",
                     static_cast<int>(ch), esp_err_to_name(err));
            ok = false;
        }
    }
    xSemaphoreGive(mtx);
    return ok;
}

bool readRaw(adc_channel_t ch, int& out_raw) {
    SemaphoreHandle_t mtx = getMutex();
    if (!mtx || xSemaphoreTake(mtx, portMAX_DELAY) != pdTRUE) {
        return false;
    }
    bool ok = false;
    if (s_unit != nullptr) {
        ok = (adc_oneshot_read(s_unit, ch, &out_raw) == ESP_OK);
    }
    xSemaphoreGive(mtx);
    return ok;
}

bool readMillivolts(adc_channel_t ch, int& out_mv, uint8_t samples) {
    SemaphoreHandle_t mtx = getMutex();
    if (!mtx || xSemaphoreTake(mtx, portMAX_DELAY) != pdTRUE) {
        return false;
    }
    if (s_unit == nullptr) {
        xSemaphoreGive(mtx);
        return false;
    }

    const uint8_t n = std::clamp<uint8_t>(samples, 1U, 32U);
    int64_t sum = 0;
    int min_v = INT_MAX;
    int max_v = INT_MIN;
    uint8_t ok_count = 0;

    for (uint8_t i = 0; i < n; ++i) {
        int raw = 0;
        if (adc_oneshot_read(s_unit, ch, &raw) == ESP_OK) {
            sum += raw;
            if (raw < min_v) min_v = raw;
            if (raw > max_v) max_v = raw;
            ++ok_count;
        }
    }

    if (ok_count == 0U) {
        xSemaphoreGive(mtx);
        return false;
    }

    int avg_raw = 0;
    if (ok_count >= 4U) {
        avg_raw = static_cast<int>((sum - min_v - max_v) / static_cast<int64_t>(ok_count - 2U));
    } else {
        avg_raw = static_cast<int>(sum / static_cast<int64_t>(ok_count));
    }

    int mv = 0;
    if (s_cali_ready && s_cali != nullptr && adc_cali_raw_to_voltage(s_cali, avg_raw, &mv) == ESP_OK) {
        out_mv = std::max(0, mv);
    } else {
        out_mv = std::max(0, (avg_raw * 3150) / 4095);
    }

    xSemaphoreGive(mtx);
    return true;
}

} // namespace a2dp_dsp::adc1_shared
