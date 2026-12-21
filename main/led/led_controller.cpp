#include "led/led_controller.h"
#include "board_config.h"
#include "led/dmx_controller.h"

#include "soc/soc_caps.h"

#if A2DP_DSP_ENABLE_LED && defined(SOC_RMT_SUPPORTED) && SOC_RMT_SUPPORTED

#include <algorithm>
#include <cstring>

#include "driver/gpio.h"
#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace a2dp_dsp {

namespace {

const char* TAG = "LED_RMT";
constexpr uint32_t kRmtResHz = 10000000U; // 10 MHz (0.1 us/tick)

struct Ws2812Encoder {
    rmt_encoder_t base;
    rmt_encoder_t* bytes_encoder;
    rmt_encoder_t* copy_encoder;
    int state;
    rmt_symbol_word_t reset_code;
};

RMT_ENCODER_FUNC_ATTR
size_t ws2812Encode(rmt_encoder_t* encoder,
                    rmt_channel_handle_t channel,
                    const void* primary_data,
                    size_t data_size,
                    rmt_encode_state_t* ret_state) {
    auto* enc = __containerof(encoder, Ws2812Encoder, base);
    rmt_encode_state_t session_state = RMT_ENCODING_RESET;
    rmt_encode_state_t state = RMT_ENCODING_RESET;
    size_t encoded_symbols = 0;

    switch (enc->state) {
        case 0:
            encoded_symbols += enc->bytes_encoder->encode(
                enc->bytes_encoder, channel, primary_data, data_size, &session_state);
            if (session_state & RMT_ENCODING_COMPLETE) {
                enc->state = 1;
            }
            if (session_state & RMT_ENCODING_MEM_FULL) {
                state = static_cast<rmt_encode_state_t>(state | RMT_ENCODING_MEM_FULL);
                goto out;
            }
            // fall-through
        case 1:
            encoded_symbols += enc->copy_encoder->encode(
                enc->copy_encoder, channel, &enc->reset_code, sizeof(enc->reset_code), &session_state);
            if (session_state & RMT_ENCODING_COMPLETE) {
                enc->state = RMT_ENCODING_RESET;
                state = static_cast<rmt_encode_state_t>(state | RMT_ENCODING_COMPLETE);
            }
            if (session_state & RMT_ENCODING_MEM_FULL) {
                state = static_cast<rmt_encode_state_t>(state | RMT_ENCODING_MEM_FULL);
                goto out;
            }
    }

out:
    *ret_state = state;
    return encoded_symbols;
}

esp_err_t ws2812Del(rmt_encoder_t* encoder) {
    auto* enc = __containerof(encoder, Ws2812Encoder, base);
    if (enc->bytes_encoder) rmt_del_encoder(enc->bytes_encoder);
    if (enc->copy_encoder) rmt_del_encoder(enc->copy_encoder);
    free(enc);
    return ESP_OK;
}

RMT_ENCODER_FUNC_ATTR
esp_err_t ws2812Reset(rmt_encoder_t* encoder) {
    auto* enc = __containerof(encoder, Ws2812Encoder, base);
    rmt_encoder_reset(enc->bytes_encoder);
    rmt_encoder_reset(enc->copy_encoder);
    enc->state = RMT_ENCODING_RESET;
    return ESP_OK;
}

esp_err_t createWs2812Encoder(rmt_encoder_handle_t* ret_encoder) {
    if (!ret_encoder) return ESP_ERR_INVALID_ARG;
    auto* enc = static_cast<Ws2812Encoder*>(rmt_alloc_encoder_mem(sizeof(Ws2812Encoder)));
    if (!enc) return ESP_ERR_NO_MEM;
    std::memset(enc, 0, sizeof(Ws2812Encoder));
    enc->base.encode = ws2812Encode;
    enc->base.del = ws2812Del;
    enc->base.reset = ws2812Reset;

    // WS2812B timing at 10 MHz: T0H=0.3us (3), T0L=0.9us (9), T1H=0.9us (9), T1L=0.3us (3)
    rmt_bytes_encoder_config_t bytes_cfg = {};
    bytes_cfg.bit0.level0 = 1;
    bytes_cfg.bit0.duration0 = 3;
    bytes_cfg.bit0.level1 = 0;
    bytes_cfg.bit0.duration1 = 9;
    bytes_cfg.bit1.level0 = 1;
    bytes_cfg.bit1.duration0 = 9;
    bytes_cfg.bit1.level1 = 0;
    bytes_cfg.bit1.duration1 = 3;
    bytes_cfg.flags.msb_first = 1;

    esp_err_t err = rmt_new_bytes_encoder(&bytes_cfg, &enc->bytes_encoder);
    if (err != ESP_OK) {
        free(enc);
        return err;
    }

    rmt_copy_encoder_config_t copy_cfg = {};
    err = rmt_new_copy_encoder(&copy_cfg, &enc->copy_encoder);
    if (err != ESP_OK) {
        rmt_del_encoder(enc->bytes_encoder);
        free(enc);
        return err;
    }

    // 300 us low reset (>= 280 us for WS2812B-V5 latch)
    enc->reset_code.level0 = 0;
    enc->reset_code.duration0 = 1500;
    enc->reset_code.level1 = 0;
    enc->reset_code.duration1 = 1500;

    *ret_encoder = &enc->base;
    return ESP_OK;
}

portMUX_TYPE s_led_mux = portMUX_INITIALIZER_UNLOCKED;
LedConfig s_cfg = defaultLedConfig(BOARD_LED_DEFAULT_COUNT, BOARD_LED_DEFAULT_BRIGHTNESS);
bool s_cfg_dirty = true;
bool s_overlay_pending = false;
uint8_t s_ov_r = 0, s_ov_g = 0, s_ov_b = 0;
uint16_t s_ov_ms = 0;
bool s_bat_ov_pending = false;
uint8_t s_bat_ov_pct = 255;
uint8_t s_bat_ov_style = 0;
uint16_t s_bat_ov_ms = 0;

LedController::StateGetterFn s_getter = nullptr;
void* s_getter_ctx = nullptr;
DmxController* s_dmx = nullptr;
TaskHandle_t s_task = nullptr;
rmt_channel_handle_t s_chan = nullptr;
rmt_encoder_handle_t s_enc = nullptr;
LedRenderer s_renderer;
uint8_t s_grb_buf[BOARD_LED_MAX_COUNT * 3U] = {};

void ledTask(void* /*arg*/) {
    int64_t prev_us = esp_timer_get_time();
    int64_t last_seq_us = 0;
    uint8_t last_seq = 0U;
    bool seq_init = false;

    rmt_transmit_config_t tx_cfg = {};
    tx_cfg.loop_count = 0;
    tx_cfg.flags.eot_level = 0;

    for (;;) {
        LedConfig cfg_snap;
        bool dirty = false;
        bool ov_pend = false;
        uint8_t ov_r = 0, ov_g = 0, ov_b = 0;
        uint16_t ov_ms = 0;
        bool bat_pend = false;
        uint8_t bat_pct = 255, bat_style = 0;
        uint16_t bat_ms = 0;

        taskENTER_CRITICAL(&s_led_mux);
        cfg_snap = s_cfg;
        dirty = s_cfg_dirty;
        s_cfg_dirty = false;
        ov_pend = s_overlay_pending;
        if (ov_pend) {
            ov_r = s_ov_r;
            ov_g = s_ov_g;
            ov_b = s_ov_b;
            ov_ms = s_ov_ms;
            s_overlay_pending = false;
        }
        bat_pend = s_bat_ov_pending;
        if (bat_pend) {
            bat_pct = s_bat_ov_pct;
            bat_style = s_bat_ov_style;
            bat_ms = s_bat_ov_ms;
            s_bat_ov_pending = false;
        }
        taskEXIT_CRITICAL(&s_led_mux);

        if (ov_pend) {
            s_renderer.triggerOverlay(ov_r, ov_g, ov_b, ov_ms);
            dirty = true;
        }
        if (bat_pend) {
            s_renderer.triggerBatteryOverlay(bat_pct, bat_style, bat_ms);
            dirty = true;
        }

        const int64_t now_us = esp_timer_get_time();
        uint32_t dt_ms = static_cast<uint32_t>(std::max<int64_t>(1, (now_us - prev_us) / 1000));
        prev_us = now_us;

        LedRenderContext ctx = s_getter ? s_getter(s_getter_ctx) : LedRenderContext{};
        if (!seq_init) {
            last_seq = ctx.audio.seq;
            seq_init = true;
        } else if (ctx.audio.seq != last_seq) {
            last_seq = ctx.audio.seq;
            last_seq_us = now_us;
        }
        ctx.audio_flowing = (last_seq_us > 0) && ((now_us - last_seq_us) < 120000);

        const LedMode mode = static_cast<LedMode>(cfg_snap.mode);
        const bool bat_active = s_renderer.hasActiveBatteryOverlay();
        const bool is_static = !bat_active &&
                               ((mode == LedMode::Off) ||
                                (cfg_snap.brightness == 0U) ||
                                (mode == LedMode::Solid && !s_renderer.hasActiveOverlay()));
        const bool dmx_active = (s_dmx != nullptr && s_dmx->isEnabled());

        if (!is_static || dirty || dmx_active) {
            const size_t tx_leds = s_renderer.renderFrame(
                cfg_snap, ctx, dt_ms, s_grb_buf, BOARD_LED_MAX_COUNT);
            if ((!is_static || dirty) && tx_leds > 0U && s_chan && s_enc) {
                rmt_transmit(s_chan, s_enc, s_grb_buf, tx_leds * 3U, &tx_cfg);
                rmt_tx_wait_all_done(s_chan, pdMS_TO_TICKS(50));
            }
        }

        if (s_dmx != nullptr) {
            s_dmx->tickAndTransmit(cfg_snap, ctx, s_grb_buf, cfg_snap.count, dt_ms);
        }

        const TickType_t wait_ticks = !is_static ? pdMS_TO_TICKS(20)
                                    : (dmx_active ? pdMS_TO_TICKS(25) : pdMS_TO_TICKS(150));
        ulTaskNotifyTake(pdTRUE, wait_ticks);
    }
}

} // namespace

bool LedController::begin(const LedConfig& initial_cfg, StateGetterFn getter, void* ctx, DmxController* dmx) {
    if (running_) return true;
    if (BOARD_LED_GPIO < 0) {
        ESP_LOGI(TAG, "WS2812B LED disabled (BOARD_LED_GPIO < 0)");
        return false;
    }

    s_getter = getter;
    s_getter_ctx = ctx;
    s_dmx = dmx;

    taskENTER_CRITICAL(&s_led_mux);
    s_cfg = sanitizeLedConfig(initial_cfg, BOARD_LED_MAX_COUNT);
    s_cfg_dirty = true;
    taskEXIT_CRITICAL(&s_led_mux);

    rmt_tx_channel_config_t chan_cfg = {};
    chan_cfg.clk_src = RMT_CLK_SRC_DEFAULT;
    chan_cfg.gpio_num = static_cast<gpio_num_t>(BOARD_LED_GPIO);
    chan_cfg.mem_block_symbols = 128;
    chan_cfg.resolution_hz = kRmtResHz;
    chan_cfg.trans_queue_depth = 2;

    esp_err_t err = rmt_new_tx_channel(&chan_cfg, &s_chan);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "rmt_new_tx_channel(GPIO %d) failed: %s", BOARD_LED_GPIO, esp_err_to_name(err));
        s_chan = nullptr;
        return false;
    }

    err = createWs2812Encoder(&s_enc);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "createWs2812Encoder failed: %s", esp_err_to_name(err));
        rmt_del_channel(s_chan);
        s_chan = nullptr;
        return false;
    }

    err = rmt_enable(s_chan);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "rmt_enable failed: %s", esp_err_to_name(err));
        rmt_del_encoder(s_enc);
        rmt_del_channel(s_chan);
        s_enc = nullptr;
        s_chan = nullptr;
        return false;
    }

    if (xTaskCreatePinnedToCore(ledTask, "LedCtrl", BOARD_LED_TASK_STACK, nullptr,
                                tskIDLE_PRIORITY + 1, &s_task, BOARD_LED_TASK_CORE) != pdPASS) {
        ESP_LOGW(TAG, "Failed to create LedCtrl task");
        rmt_disable(s_chan);
        rmt_del_encoder(s_enc);
        rmt_del_channel(s_chan);
        s_enc = nullptr;
        s_chan = nullptr;
        s_task = nullptr;
        return false;
    }

    running_ = true;
    ESP_LOGI(TAG, "WS2812B RMT started (GPIO=%d, count=%u/%u, mode=%s, bri=%u%%, Core=%d)",
             BOARD_LED_GPIO, s_cfg.count, BOARD_LED_MAX_COUNT,
             ledModeToStr(static_cast<LedMode>(s_cfg.mode)), s_cfg.brightness, BOARD_LED_TASK_CORE);
    return true;
}

void LedController::setConfig(const LedConfig& cfg) {
    const LedConfig clean = sanitizeLedConfig(cfg, BOARD_LED_MAX_COUNT);
    taskENTER_CRITICAL(&s_led_mux);
    s_cfg = clean;
    s_cfg_dirty = true;
    taskEXIT_CRITICAL(&s_led_mux);
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

void LedController::triggerStatusOverlay(uint8_t r, uint8_t g, uint8_t b, uint16_t duration_ms) {
    taskENTER_CRITICAL(&s_led_mux);
    s_ov_r = r;
    s_ov_g = g;
    s_ov_b = b;
    s_ov_ms = duration_ms;
    s_overlay_pending = true;
    taskEXIT_CRITICAL(&s_led_mux);
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

void LedController::triggerBatteryOverlay(uint8_t pct, uint8_t style, uint16_t duration_ms) {
    taskENTER_CRITICAL(&s_led_mux);
    s_bat_ov_pct = pct;
    s_bat_ov_style = style;
    s_bat_ov_ms = duration_ms;
    s_bat_ov_pending = true;
    taskEXIT_CRITICAL(&s_led_mux);
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

void LedController::wake() {
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

bool LedController::isRunning() const {
    return running_;
}

} // namespace a2dp_dsp

#else // !A2DP_DSP_ENABLE_LED || !SOC_RMT_SUPPORTED

namespace a2dp_dsp {
bool LedController::begin(const LedConfig&, StateGetterFn, void*, DmxController*) { return false; }
void LedController::setConfig(const LedConfig&) {}
void LedController::triggerStatusOverlay(uint8_t, uint8_t, uint8_t, uint16_t) {}
void LedController::triggerBatteryOverlay(uint8_t, uint8_t, uint16_t) {}
void LedController::wake() {}
bool LedController::isRunning() const { return false; }
} // namespace a2dp_dsp

#endif
