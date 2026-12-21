#include "control/power_controller.h"
#include "board_config.h"

#include <cstdlib>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#if BOARD_HAS_VBAT_ADC
#include "control/adc1_shared.h"
#endif

namespace a2dp_dsp {

namespace {
const char* TAG = "PWR_CTRL";
#if A2DP_DSP_ENABLE_POWER_CTRL
portMUX_TYPE s_power_mux = portMUX_INITIALIZER_UNLOCKED;

void configureOutput(int pin, int level) {
    const auto gpio = static_cast<gpio_num_t>(pin);
    gpio_reset_pin(gpio);
    gpio_set_level(gpio, level);
    gpio_set_direction(gpio, GPIO_MODE_OUTPUT);
}
#endif
} // namespace

bool PowerController::isVinPresent() const {
    return vin_present_.load();
}

void PowerController::setBatteryConfig(const BatteryConfig& cfg) {
    const BatteryConfig clean = sanitizeBatteryConfig(cfg);
#if A2DP_DSP_ENABLE_POWER_CTRL
    taskENTER_CRITICAL(&s_power_mux);
    bat_cfg_ = clean;
    bat_cfg_dirty_ = true;
    taskEXIT_CRITICAL(&s_power_mux);
#else
    bat_cfg_ = clean;
    bat_cfg_dirty_ = true;
#endif
}

void PowerController::setBatteryChangeCallback(BatteryChangeFn fn, void* ctx) {
#if A2DP_DSP_ENABLE_POWER_CTRL
    taskENTER_CRITICAL(&s_power_mux);
    bat_change_cb_ = fn;
    bat_change_ctx_ = ctx;
    taskEXIT_CRITICAL(&s_power_mux);
#else
    bat_change_cb_ = fn;
    bat_change_ctx_ = ctx;
#endif
}

BatteryState PowerController::batteryState() const {
#if A2DP_DSP_ENABLE_POWER_CTRL
    taskENTER_CRITICAL(&s_power_mux);
    const BatteryState st = bat_state_;
    taskEXIT_CRITICAL(&s_power_mux);
    return st;
#else
    return bat_state_;
#endif
}

void PowerController::latchEarly() {
    bat_cfg_ = defaultBatteryConfig(BOARD_HAS_VBAT_ADC != 0, BOARD_VBAT_R_TOP_DEFAULT_KOHM);
    bat_cfg_dirty_ = true;

#if A2DP_DSP_ENABLE_POWER_CTRL
    configureOutput(BOARD_AMP_EN_GPIO, 0);
    configureOutput(BOARD_PWR_HOLD_GPIO, 0);

    const auto button = static_cast<gpio_num_t>(BOARD_PWR_BTN_SENSE_GPIO);
    gpio_reset_pin(button);
    gpio_set_direction(button, GPIO_MODE_INPUT);
    gpio_set_pull_mode(button, GPIO_PULLUP_ONLY);

#if BOARD_HAS_VBAT_ADC
    // Floating input: NEVER enable internal pulldown (it would load the 22 kOhm divider!)
    const auto vin = static_cast<gpio_num_t>(BOARD_VIN_OK_GPIO);
    gpio_reset_pin(vin);
    gpio_set_direction(vin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(vin, GPIO_FLOATING);

    bool vin_ok = false;
    if (adc1_shared::ensureUnit() && adc1_shared::configChannel(BOARD_VIN_OK_ADC_CH, ADC_ATTEN_DB_12)) {
        int pin_mv = 0;
        if (adc1_shared::readMillivolts(BOARD_VIN_OK_ADC_CH, pin_mv, 8)) {
            vin_ok = (pin_mv >= BOARD_VBAT_VIN_PRESENT_PIN_MV);
            bat_state_.pin_mv = static_cast<uint16_t>(std::clamp(pin_mv, 0, 65535));
            bat_state_.vin_present = vin_ok;
            ESP_LOGI(TAG, "Early VIN ADC: %d mV (%s)", pin_mv, vin_ok ? "PRESENT" : "ABSENT");
        } else {
            ESP_LOGW(TAG, "Early VIN ADC read failed");
        }
    } else {
        ESP_LOGW(TAG, "Early VIN ADC init failed");
    }
    vin_present_.store(vin_ok);
#elif BOARD_VIN_OK_GPIO >= 0
    const auto vin = static_cast<gpio_num_t>(BOARD_VIN_OK_GPIO);
    gpio_reset_pin(vin);
    gpio_set_direction(vin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(vin, GPIO_PULLDOWN_ONLY);
    vin_present_.store(gpio_get_level(vin) != 0);
#else
    vin_present_.store(true);
#endif

    if (isVinPresent()) {
        gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 1);
        state_ = State::Starting;
    }
    ESP_LOGI(TAG, "Power initial state: %s", state_ == State::Starting ? "latched" : "USB standby");
    // Monitor VIN during audio/Bluetooth initialization as well as normal operation.
    if (xTaskCreatePinnedToCore(taskEntry, "pwr_btn", 3584, this, 3,
                              reinterpret_cast<TaskHandle_t*>(&task_handle_), 0) != pdPASS) {
        gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 0);
        state_ = State::Off;
        ESP_LOGW(TAG, "Failed to create power monitor task");
    }
#else
    vin_present_.store(true);
#endif
}

bool PowerController::begin(ShutdownFn shutdown_cb, void* ctx,
                            ShortPressFn short_press_cb, void* short_ctx) {
    shutdown_cb_ = shutdown_cb;
    shutdown_ctx_ = ctx;
    short_press_cb_ = short_press_cb;
    short_press_ctx_ = short_ctx;

#if A2DP_DSP_ENABLE_POWER_CTRL
    if (!task_handle_) return false;

    vTaskDelay(pdMS_TO_TICKS(BOARD_AMP_UNMUTE_DELAY_MS));
    taskENTER_CRITICAL(&s_power_mux);
    if (state_ == State::Starting && vin_present_.load()) {
        state_ = State::Running;
    }
    taskEXIT_CRITICAL(&s_power_mux);
    setAmpEnabled(true);
#endif
    return true;
}

void PowerController::setAmpEnabled(bool en) {
#if A2DP_DSP_ENABLE_POWER_CTRL
    taskENTER_CRITICAL(&s_power_mux);
    const bool allowed = en && state_ == State::Running && vin_present_.load();
    gpio_set_level(static_cast<gpio_num_t>(BOARD_AMP_EN_GPIO), allowed ? 1 : 0);
    amp_enabled_ = allowed;
    taskEXIT_CRITICAL(&s_power_mux);
    ESP_LOGI(TAG, "Amplifier power -> %s", allowed ? "ON" : "OFF");
#else
    amp_enabled_ = en;
#endif
}

bool PowerController::isButtonPressed() const {
#if A2DP_DSP_ENABLE_POWER_CTRL
    return gpio_get_level(static_cast<gpio_num_t>(BOARD_PWR_BTN_SENSE_GPIO)) == 0;
#else
    return false;
#endif
}

void PowerController::requestShutdown() {
#if A2DP_DSP_ENABLE_POWER_CTRL
    taskENTER_CRITICAL(&s_power_mux);
    if (state_ != State::Running && state_ != State::Starting) {
        taskEXIT_CRITICAL(&s_power_mux);
        return;
    }
    state_ = State::ShuttingDown;
    taskEXIT_CRITICAL(&s_power_mux);
    ESP_LOGW(TAG, "Shutdown requested: playing chime, muting amp & saving NVS...");
    if (shutdown_cb_) {
        shutdown_cb_(shutdown_ctx_);
    }
    setAmpEnabled(false);
    vTaskDelay(pdMS_TO_TICKS(250));

    taskENTER_CRITICAL(&s_power_mux);
    gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 0);
    state_ = State::Off;
    taskEXIT_CRITICAL(&s_power_mux);
#else
    // Proto V1 has no power latch.
    if (shutdown_cb_) {
        shutdown_cb_(shutdown_ctx_);
    }
#endif
}

void PowerController::taskEntry(void* arg) {
    static_cast<PowerController*>(arg)->taskLoop();
}

void PowerController::taskLoop() {
#if A2DP_DSP_ENABLE_POWER_CTRL
    TickType_t press_start = 0;
    bool armed = false;
    bool pressing = false;
    State previous = State::Starting;
#if BOARD_HAS_VBAT_ADC
    uint8_t bat_ticks = 10; // sample on first iteration
    uint8_t last_notified_pct = 255;
    bool last_notified_vin = false;
    bool last_notified_low = false;
    uint32_t last_notified_mv = 0;
    int64_t last_notify_us = 0;
    bool notify_init = false;
#endif

    while (true) {
#if BOARD_HAS_VBAT_ADC
        // Sample battery ADC OUTSIDE s_power_mux (adc1_shared takes a FreeRTOS mutex)
        if (++bat_ticks >= 10) {
            bat_ticks = 0;
            int pin_mv = 0;
            if (adc1_shared::readMillivolts(BOARD_VIN_OK_ADC_CH, pin_mv, 16)) {
                const bool vin_ok = (pin_mv >= BOARD_VBAT_VIN_PRESENT_PIN_MV);
                vin_present_.store(vin_ok);

                BatteryConfig cfg_snap;
                bool cfg_dirty = false;
                BatteryChangeFn cb = nullptr;
                void* cb_ctx = nullptr;
                taskENTER_CRITICAL(&s_power_mux);
                cfg_snap = bat_cfg_;
                cfg_dirty = bat_cfg_dirty_;
                bat_cfg_dirty_ = false;
                cb = bat_change_cb_;
                cb_ctx = bat_change_ctx_;
                taskEXIT_CRITICAL(&s_power_mux);

                if (cfg_dirty) {
                    estimator_.resetDisplay();
                }

                const BatteryState st = estimator_.update(
                    static_cast<uint16_t>(std::clamp(pin_mv, 0, 65535)),
                    200U,
                    cfg_snap,
                    BOARD_VBAT_R_BOT_KOHM,
                    BOARD_VBAT_VIN_PRESENT_PIN_MV);

                taskENTER_CRITICAL(&s_power_mux);
                bat_state_ = st;
                const State cur_st = state_.load();
                taskEXIT_CRITICAL(&s_power_mux);

                const int64_t now_us = esp_timer_get_time();
                const bool mv_shifted = (std::abs(static_cast<int32_t>(st.vbat_mv) -
                                                  static_cast<int32_t>(last_notified_mv)) >= 150) &&
                                        ((now_us - last_notify_us) >= 5000000);
                if (cb && (!notify_init ||
                           st.display_pct != last_notified_pct ||
                           st.vin_present != last_notified_vin ||
                           st.low_warning != last_notified_low ||
                           mv_shifted)) {
                    notify_init = true;
                    last_notified_pct = st.display_pct;
                    last_notified_vin = st.vin_present;
                    last_notified_low = st.low_warning;
                    last_notified_mv = st.vbat_mv;
                    last_notify_us = now_us;
                    cb(st, cb_ctx);
                }

                if (st.cutoff_triggered && cur_st == State::Running) {
                    ESP_LOGW(TAG, "Low-battery cutoff triggered (%lu mV)",
                             static_cast<unsigned long>(st.vbat_mv));
                    requestShutdown();
                }
            }
        }
#elif BOARD_VIN_OK_GPIO >= 0
        vin_present_.store(gpio_get_level(static_cast<gpio_num_t>(BOARD_VIN_OK_GPIO)) != 0);
#endif

        taskENTER_CRITICAL(&s_power_mux);
        if (!vin_present_.load() && state_ != State::Off) {
            gpio_set_level(static_cast<gpio_num_t>(BOARD_AMP_EN_GPIO), 0);
            gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 0);
            amp_enabled_ = false;
            if (state_ != State::ShuttingDown) state_ = State::Off;
        }
        State state = state_;
        taskEXIT_CRITICAL(&s_power_mux);

        if (state != previous) {
            armed = false;
            pressing = false;
            previous = state;
        }
        const bool pressed = isButtonPressed();
        if (!pressed) {
            if (pressing && state == State::Running) {
                const uint32_t held_ms = (xTaskGetTickCount() - press_start) * portTICK_PERIOD_MS;
                if (held_ms >= BOARD_PWR_SHORT_MIN_MS && held_ms <= BOARD_PWR_SHORT_MAX_MS &&
                    short_press_cb_) {
                    short_press_cb_(short_press_ctx_);
                }
            }
            armed = true;
            pressing = false;
        } else if (armed && state == State::Running) {
            if (!pressing) {
                pressing = true;
                press_start = xTaskGetTickCount();
            } else if ((xTaskGetTickCount() - press_start) * portTICK_PERIOD_MS >= BOARD_PWR_OFF_HOLD_MS) {
                pressing = false;
                armed = false;
                requestShutdown();
            }
        } else if (armed && state == State::Off) {
            if (!pressing) {
                pressing = true;
                press_start = xTaskGetTickCount();
            } else if ((xTaskGetTickCount() - press_start) * portTICK_PERIOD_MS >= 50 && isVinPresent()) {
                // A fresh boot restores the saved codec configuration after shutdown.
                gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 1);
                esp_restart();
            }
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
#endif
    task_handle_ = nullptr;
    vTaskDelete(nullptr);
}

} // namespace a2dp_dsp
