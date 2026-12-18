#include "control/power_controller.h"
#include "board_config.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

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
#if BOARD_VIN_OK_GPIO >= 0
    return gpio_get_level(static_cast<gpio_num_t>(BOARD_VIN_OK_GPIO)) != 0;
#else
    return true; // Earlier hardware has no VIN feedback.
#endif
}

void PowerController::latchEarly() {
#if A2DP_DSP_ENABLE_POWER_CTRL
    configureOutput(BOARD_AMP_EN_GPIO, 0);
    configureOutput(BOARD_PWR_HOLD_GPIO, 0);

    const auto button = static_cast<gpio_num_t>(BOARD_PWR_BTN_SENSE_GPIO);
    gpio_reset_pin(button);
    gpio_set_direction(button, GPIO_MODE_INPUT);
    gpio_set_pull_mode(button, GPIO_PULLUP_ONLY);

#if BOARD_VIN_OK_GPIO >= 0
    const auto vin = static_cast<gpio_num_t>(BOARD_VIN_OK_GPIO);
    gpio_reset_pin(vin);
    gpio_set_direction(vin, GPIO_MODE_INPUT);
    gpio_set_pull_mode(vin, GPIO_PULLDOWN_ONLY);
#endif

    if (isVinPresent()) {
        gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 1);
        state_ = State::Starting;
    }
    ESP_LOGI(TAG, "Power initial state: %s", state_ == State::Starting ? "latched" : "USB standby");
    // Monitor VIN during audio/Bluetooth initialization as well as normal operation.
    if (xTaskCreatePinnedToCore(taskEntry, "pwr_btn", 3072, this, 3,
                              reinterpret_cast<TaskHandle_t*>(&task_handle_), 0) != pdPASS) {
        gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 0);
        state_ = State::Off;
        ESP_LOGW(TAG, "Failed to create power monitor task");
    }
#endif
}

bool PowerController::begin(ShutdownFn shutdown_cb, void* ctx) {
    shutdown_cb_ = shutdown_cb;
    shutdown_ctx_ = ctx;

#if A2DP_DSP_ENABLE_POWER_CTRL
    if (!task_handle_) return false;

    vTaskDelay(pdMS_TO_TICKS(BOARD_AMP_UNMUTE_DELAY_MS));
    taskENTER_CRITICAL(&s_power_mux);
    if (state_ == State::Starting && isVinPresent()) {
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
    const bool allowed = en && state_ == State::Running && isVinPresent();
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
    while (true) {
        taskENTER_CRITICAL(&s_power_mux);
        if (!isVinPresent() && state_ != State::Off) {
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
            armed = true;
            pressing = false;
        } else if (armed && state == State::Running) {
            if (!pressing) {
                pressing = true;
                press_start = xTaskGetTickCount();
            } else if ((xTaskGetTickCount() - press_start) * portTICK_PERIOD_MS >= BOARD_PWR_OFF_HOLD_MS) {
                requestShutdown();
                armed = false;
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
