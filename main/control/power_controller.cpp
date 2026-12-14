#include "control/power_controller.h"
#include "board_config.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace a2dp_dsp {

namespace {
const char* TAG = "PWR_CTRL";
} // namespace

void PowerController::latchEarly() {
#if A2DP_DSP_ENABLE_POWER_CTRL && (BOARD_PWR_HOLD_GPIO >= 0) && (BOARD_AMP_EN_GPIO >= 0)
    // Latch power immediately so releasing the power button doesn't drop the Buck
    gpio_reset_pin(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO));
    gpio_set_direction(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), GPIO_MODE_OUTPUT);
    gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 1);

    // Keep amplifier rail OFF during ESP32/ES8388 initialization (anti-ploc)
    gpio_reset_pin(static_cast<gpio_num_t>(BOARD_AMP_EN_GPIO));
    gpio_set_direction(static_cast<gpio_num_t>(BOARD_AMP_EN_GPIO), GPIO_MODE_OUTPUT);
    gpio_set_level(static_cast<gpio_num_t>(BOARD_AMP_EN_GPIO), 0);

#if BOARD_PWR_BTN_SENSE_GPIO >= 0
    gpio_reset_pin(static_cast<gpio_num_t>(BOARD_PWR_BTN_SENSE_GPIO));
    gpio_set_direction(static_cast<gpio_num_t>(BOARD_PWR_BTN_SENSE_GPIO), GPIO_MODE_INPUT);
    gpio_set_pull_mode(static_cast<gpio_num_t>(BOARD_PWR_BTN_SENSE_GPIO), GPIO_PULLUP_ONLY);
#endif

    latched_ = true;
    amp_enabled_ = false;
    ESP_LOGI(TAG, "Power latched (HOLD=IO%d, AMP_EN=IO%d, SENSE=IO%d)",
             BOARD_PWR_HOLD_GPIO, BOARD_AMP_EN_GPIO, BOARD_PWR_BTN_SENSE_GPIO);
#endif
}

bool PowerController::begin(ShutdownFn shutdown_cb, void* ctx) {
    shutdown_cb_ = shutdown_cb;
    shutdown_ctx_ = ctx;

#if A2DP_DSP_ENABLE_POWER_CTRL && (BOARD_PWR_HOLD_GPIO >= 0)
    if (!latched_) {
        latchEarly();
    }
    if (BOARD_AMP_UNMUTE_DELAY_MS > 0) {
        vTaskDelay(pdMS_TO_TICKS(BOARD_AMP_UNMUTE_DELAY_MS));
    }
    setAmpEnabled(true);

    if (!task_handle_) {
        BaseType_t ok = xTaskCreatePinnedToCore(
            taskEntry, "pwr_btn", 3072, this, 3,
            reinterpret_cast<TaskHandle_t*>(&task_handle_), 0);
        if (ok != pdPASS) {
            ESP_LOGW(TAG, "Failed to create power monitor task");
            return false;
        }
    }
    return true;
#else
    return true;
#endif
}

void PowerController::setAmpEnabled(bool en) {
#if A2DP_DSP_ENABLE_POWER_CTRL && (BOARD_AMP_EN_GPIO >= 0)
    gpio_set_level(static_cast<gpio_num_t>(BOARD_AMP_EN_GPIO), en ? 1 : 0);
    amp_enabled_ = en;
    ESP_LOGI(TAG, "Amplifier power -> %s", en ? "ON" : "OFF");
#else
    amp_enabled_ = en;
#endif
}

bool PowerController::isButtonPressed() const {
#if A2DP_DSP_ENABLE_POWER_CTRL && (BOARD_PWR_BTN_SENSE_GPIO >= 0)
    return gpio_get_level(static_cast<gpio_num_t>(BOARD_PWR_BTN_SENSE_GPIO)) == 0;
#else
    return false;
#endif
}

void PowerController::requestShutdown() {
#if A2DP_DSP_ENABLE_POWER_CTRL && (BOARD_PWR_HOLD_GPIO >= 0)
    if (shutting_down_) return;
    shutting_down_ = true;
    ESP_LOGW(TAG, "Shutdown requested: playing chime, muting amp & saving NVS...");

    // Chime + NVS save first: the amp must still be powered to hear the shutdown sound
    if (shutdown_cb_) {
        shutdown_cb_(shutdown_ctx_);
    }
    setAmpEnabled(false);
    vTaskDelay(pdMS_TO_TICKS(250));

    ESP_LOGW(TAG, "Releasing PWR_HOLD (IO%d -> LOW)", BOARD_PWR_HOLD_GPIO);
    gpio_set_level(static_cast<gpio_num_t>(BOARD_PWR_HOLD_GPIO), 0);
    latched_ = false;
#else
    // Proto V1 (no power latch): still chime, mute and save so `poweroff` is meaningful
    if (shutdown_cb_) {
        shutdown_cb_(shutdown_ctx_);
    }
#endif
}

void PowerController::taskEntry(void* arg) {
    static_cast<PowerController*>(arg)->taskLoop();
}

void PowerController::taskLoop() {
#if A2DP_DSP_ENABLE_POWER_CTRL && (BOARD_PWR_BTN_SENSE_GPIO >= 0)
    // Wait until the boot button press is released before arming long-press shutdown
    while (isButtonPressed()) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    TickType_t press_start = 0;
    bool pressing = false;
    while (!shutting_down_) {
        if (isButtonPressed()) {
            if (!pressing) {
                pressing = true;
                press_start = xTaskGetTickCount();
            } else {
                const TickType_t held_ms =
                    (xTaskGetTickCount() - press_start) * portTICK_PERIOD_MS;
                if (held_ms >= BOARD_PWR_OFF_HOLD_MS) {
                    requestShutdown();
                    break;
                }
            }
        } else {
            pressing = false;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
#endif
    task_handle_ = nullptr;
    vTaskDelete(nullptr);
}

} // namespace a2dp_dsp
