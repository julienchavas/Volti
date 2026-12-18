#include "led/dmx_controller.h"
#include "board_config.h"

#if A2DP_DSP_ENABLE_DMX

#include <algorithm>
#include <cstring>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led/dmx_engine.h"

namespace a2dp_dsp {

namespace {

const char* TAG = "DMX_TX";
constexpr uart_port_t kUartPort = static_cast<uart_port_t>(BOARD_DMX_UART_PORT);
constexpr uint32_t kDmxBaud = 250000U;
constexpr uint32_t kBreakBaud = 90000U; // 1 byte 0x00 @ 90 kbps = ~100 us LOW break + ~22 us stop HIGH MAB

portMUX_TYPE s_dmx_mux = portMUX_INITIALIZER_UNLOCKED;
DmxConfig s_cfg = defaultDmxConfig(BOARD_DMX_DEFAULT_BRIGHTNESS);
DmxEngine s_engine;
uint8_t s_slots[kDmxUniverseSize + 1U] = {};
bool s_uart_ready = false;
bool s_uart_failed = false;
bool s_was_enabled = false;
uint16_t s_last_tx_slots = BOARD_DMX_MIN_SLOTS;

bool ensureUartInstalled() {
    if (s_uart_ready) return true;
    if (s_uart_failed || BOARD_DMX_TX_GPIO < 0) return false;

    uart_config_t ucfg = {};
    ucfg.baud_rate = kDmxBaud;
    ucfg.data_bits = UART_DATA_8_BITS;
    ucfg.parity = UART_PARITY_DISABLE;
    ucfg.stop_bits = UART_STOP_BITS_2;
    ucfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    ucfg.source_clk = UART_SCLK_DEFAULT;

    esp_err_t err = uart_driver_install(kUartPort, 256, 640, 0, nullptr, 0);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "uart_driver_install(UART%d) failed: %s", BOARD_DMX_UART_PORT, esp_err_to_name(err));
        s_uart_failed = true;
        return false;
    }
    err = uart_param_config(kUartPort, &ucfg);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "uart_param_config(UART%d) failed: %s", BOARD_DMX_UART_PORT, esp_err_to_name(err));
        uart_driver_delete(kUartPort);
        s_uart_failed = true;
        return false;
    }
    err = uart_set_pin(kUartPort, BOARD_DMX_TX_GPIO, UART_PIN_NO_CHANGE,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "uart_set_pin(TX=%d) failed: %s", BOARD_DMX_TX_GPIO, esp_err_to_name(err));
        uart_driver_delete(kUartPort);
        s_uart_failed = true;
        return false;
    }

#if BOARD_DMX_DE_GPIO >= 0
    gpio_config_t gcfg = {};
    gcfg.pin_bit_mask = 1ULL << BOARD_DMX_DE_GPIO;
    gcfg.mode = GPIO_MODE_OUTPUT;
    gpio_config(&gcfg);
    gpio_set_level(static_cast<gpio_num_t>(BOARD_DMX_DE_GPIO), 1);
#endif

    s_uart_ready = true;
    ESP_LOGI(TAG, "DMX512-A UART%d initialized (TX GPIO=%d, 250 kbps 8N2)",
             BOARD_DMX_UART_PORT, BOARD_DMX_TX_GPIO);
    return true;
}

void transmitDmxFrame(uint16_t tx_slots) {
    if (!ensureUartInstalled()) return;
    const uint16_t slots = std::min<uint16_t>(kDmxUniverseSize, std::max<uint16_t>(BOARD_DMX_MIN_SLOTS, tx_slots));
    uart_wait_tx_done(kUartPort, pdMS_TO_TICKS(30));

    // DMX Break (>88 us low) + Mark After Break (>8 us high)
    uart_set_baudrate(kUartPort, kBreakBaud);
    const uint8_t brk = 0x00U;
    uart_write_bytes(kUartPort, &brk, 1);
    uart_wait_tx_done(kUartPort, pdMS_TO_TICKS(5));

    uart_set_baudrate(kUartPort, kDmxBaud);
    uart_write_bytes(kUartPort, s_slots, 1U + slots);
}

} // namespace

void DmxController::setConfig(const DmxConfig& cfg) {
    const DmxConfig clean = sanitizeDmxConfig(cfg);
    taskENTER_CRITICAL(&s_dmx_mux);
    s_cfg = clean;
    taskEXIT_CRITICAL(&s_dmx_mux);
}

void DmxController::triggerFlash(uint16_t duration_ms, bool hold) {
    taskENTER_CRITICAL(&s_dmx_mux);
    s_engine.triggerFlash(duration_ms, hold);
    taskEXIT_CRITICAL(&s_dmx_mux);
}

void DmxController::stopFlash() {
    taskENTER_CRITICAL(&s_dmx_mux);
    s_engine.stopFlash();
    taskEXIT_CRITICAL(&s_dmx_mux);
}

bool DmxController::isFlashActive() const {
    taskENTER_CRITICAL(&s_dmx_mux);
    const bool act = s_engine.isFlashActive();
    taskEXIT_CRITICAL(&s_dmx_mux);
    return act;
}

bool DmxController::setChannelOverride(uint16_t ch, uint8_t val) {
    taskENTER_CRITICAL(&s_dmx_mux);
    const bool ok = s_engine.setOverride(ch, val);
    taskEXIT_CRITICAL(&s_dmx_mux);
    return ok;
}

void DmxController::clearChannelOverrides() {
    taskENTER_CRITICAL(&s_dmx_mux);
    s_engine.clearOverrides();
    taskEXIT_CRITICAL(&s_dmx_mux);
}

bool DmxController::isEnabled() const {
    taskENTER_CRITICAL(&s_dmx_mux);
    const bool en = (s_cfg.enabled != 0U);
    taskEXIT_CRITICAL(&s_dmx_mux);
    return en;
}

void DmxController::markEarly() {
    if (BOARD_DMX_TX_GPIO < 0) return;
    const auto pin = static_cast<gpio_num_t>(BOARD_DMX_TX_GPIO);
    gpio_reset_pin(pin);
    gpio_set_level(pin, 1);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
}

void DmxController::tickAndTransmit(const LedConfig& led_cfg,
                                    const LedRenderContext& ctx,
                                    const uint8_t* led_grb,
                                    size_t led_count,
                                    uint32_t dt_ms) {
    DmxConfig cfg_snap;
    taskENTER_CRITICAL(&s_dmx_mux);
    cfg_snap = s_cfg;
    taskEXIT_CRITICAL(&s_dmx_mux);

    if (cfg_snap.enabled == 0U) {
        if (s_was_enabled && s_uart_ready) {
            std::memset(s_slots, 0, sizeof(s_slots));
            transmitDmxFrame(s_last_tx_slots);
        }
        s_was_enabled = false;
        return;
    }

    s_was_enabled = true;
    uint16_t tx_slots = BOARD_DMX_MIN_SLOTS;
    taskENTER_CRITICAL(&s_dmx_mux);
    tx_slots = s_engine.renderUniverse(cfg_snap, led_cfg, ctx, led_grb, led_count, dt_ms, s_slots);
    taskEXIT_CRITICAL(&s_dmx_mux);

    s_last_tx_slots = tx_slots;
    transmitDmxFrame(tx_slots);
}

} // namespace a2dp_dsp

#else // !A2DP_DSP_ENABLE_DMX

namespace a2dp_dsp {
void DmxController::markEarly() {}
void DmxController::setConfig(const DmxConfig&) {}
void DmxController::triggerFlash(uint16_t, bool) {}
void DmxController::stopFlash() {}
bool DmxController::isFlashActive() const { return false; }
bool DmxController::setChannelOverride(uint16_t, uint8_t) { return false; }
void DmxController::clearChannelOverrides() {}
bool DmxController::isEnabled() const { return false; }
void DmxController::tickAndTransmit(const LedConfig&, const LedRenderContext&, const uint8_t*, size_t, uint32_t) {}
} // namespace a2dp_dsp

#endif
