#include "audio/audio_pipeline.h"
#include "audio/es8388_driver.h"
#include "board_config.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_bt_api.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "AudioTools.h"
// AudioFaustDSP.h assumes Arduino's ESP.getFreePsram()/ps_malloc() when ESP32 is defined
#if defined(ESP32) && !defined(ARDUINO)
#  undef ESP32
#  include "AudioTools/AudioLibs/AudioFaust.h"
#  define ESP32 1
#else
#  include "AudioTools/AudioLibs/AudioFaust.h"
#endif
#include "dsp/dynamic_bass_dsp.h"
#if A2DP_DSP_ENABLE_LINE_OUT
#include "driver/i2s_std.h"
#endif
#include "BluetoothA2DPSinkQueued.h"
#if CONFIG_BT_A2DP_USE_EXTERNAL_CODEC
// External codec mode: the stack hands over encoded frames, decoded here (SBC + AAC)
#  include "AudioTools/AudioCodecs/CodecSBC.h"
#  include "AudioTools/AudioCodecs/CodecAACHelix.h"
#  include "A2DPDecoderSBC.h"
#  include "A2DPDecoderAAC.h"
#endif

namespace a2dp_dsp {

namespace {

const char* TAG = "AUDIO_PIPE";
constexpr int64_t kAutoAuxHoldoffUs = 500000; // 500 ms grace period on A2DP pause/track skip

SemaphoreHandle_t s_dsp_mutex = nullptr;

std::atomic<uint8_t> s_source_mode{static_cast<uint8_t>(AudioSourceMode::Auto)};
std::atomic<bool>    s_a2dp_playing{false};
std::atomic<int64_t> s_a2dp_stop_us{0};
std::atomic<int64_t> s_last_bt_mix_write_us{0};
std::atomic<uint8_t> s_active_source{static_cast<uint8_t>(ActiveAudioSource::None)};

class AuxMixRing {
public:
    void clear() {
        taskENTER_CRITICAL(&mux_);
        head_ = 0;
        tail_ = 0;
        count_ = 0;
        taskEXIT_CRITICAL(&mux_);
    }

    void push(const int16_t* frames, size_t n) {
        if (!frames || n == 0) return;
        taskENTER_CRITICAL(&mux_);
        for (size_t i = 0; i < n; ++i) {
            const size_t dst = head_ * 2U;
            buf_[dst]      = frames[i * 2U];
            buf_[dst + 1U] = frames[i * 2U + 1U];
            head_ = (head_ + 1U) % kCapacityFrames;
            if (count_ == kCapacityFrames) {
                tail_ = (tail_ + 1U) % kCapacityFrames;
            } else {
                ++count_;
            }
        }
        if (count_ > kMaxLatencyFrames) {
            const size_t excess = count_ - kMaxLatencyFrames;
            tail_ = (tail_ + excess) % kCapacityFrames;
            count_ = kMaxLatencyFrames;
        }
        taskEXIT_CRITICAL(&mux_);
    }

    void pop(int16_t* out, size_t n) {
        if (!out || n == 0) return;
        size_t avail = 0;
        taskENTER_CRITICAL(&mux_);
        avail = std::min(n, count_);
        for (size_t i = 0; i < avail; ++i) {
            const size_t src = tail_ * 2U;
            out[i * 2U]      = buf_[src];
            out[i * 2U + 1U] = buf_[src + 1U];
            tail_ = (tail_ + 1U) % kCapacityFrames;
        }
        count_ -= avail;
        taskEXIT_CRITICAL(&mux_);

        if (avail < n) {
            std::memset(out + avail * 2U, 0, (n - avail) * 2U * sizeof(int16_t));
        }
    }

private:
    static constexpr size_t kCapacityFrames   = 1536; // ~34.8 ms stereo ring
    static constexpr size_t kMaxLatencyFrames = 1024; // ~23.2 ms max queued latency
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
    int16_t buf_[kCapacityFrames * 2U] = {};
    size_t head_  = 0;
    size_t tail_  = 0;
    size_t count_ = 0;
};

AuxMixRing s_aux_mix_ring;

AudioPipeline::SourceChangeFn s_src_notify_fn = nullptr;
void* s_src_notify_ctx = nullptr;

Es8388Driver s_es8388;
char s_a2dp_name[32] = A2DP_DSP_DEVICE_NAME;

// -----------------------------------------------------------------------------
// AVRCP media state (written from the Bluedroid BTC task, read by BLE/CLI)
// -----------------------------------------------------------------------------
portMUX_TYPE s_media_mux = portMUX_INITIALIZER_UNLOCKED;
MediaInfo s_media;
AudioPipeline::SourceChangeFn s_media_notify_fn = nullptr;
void* s_media_notify_ctx = nullptr;
constexpr uint32_t kAvrcPlayPosIntervalS = 5;

/// Copies a UTF-8 string, truncating on a code-point boundary (never splits a
/// multi-byte sequence) and replacing control characters by spaces.
void copyUtf8Truncated(char* dst, size_t dst_size, const uint8_t* src) {
    if (!dst || dst_size == 0) return;
    size_t n = 0;
    if (src) {
        while (src[n] != 0 && n < dst_size - 1) ++n;
        if (src[n] != 0) {
            // Truncated: step back to the start of the last (possibly partial) code point
            while (n > 0 && (src[n] & 0xC0U) == 0x80U) --n;
        }
    }
    for (size_t i = 0; i < n; ++i) {
        const uint8_t c = src[i];
        dst[i] = (c < 0x20U || c == 0x7FU) ? ' ' : static_cast<char>(c);
    }
    dst[n] = '\0';
}

void notifyMediaChanged() {
    if (s_media_notify_fn) {
        s_media_notify_fn(s_media_notify_ctx);
    }
}

void onAvrcConnectionState(bool connected) {
    ESP_LOGI(TAG, "AVRCP %s", connected ? "connected" : "disconnected");
    taskENTER_CRITICAL(&s_media_mux);
    if (!connected) {
        s_media = MediaInfo{};
    }
    s_media.avrc_connected = connected;
    taskEXIT_CRITICAL(&s_media_mux);
    notifyMediaChanged();
}

void onAvrcMetadata(uint8_t attr_id, const uint8_t* text) {
    taskENTER_CRITICAL(&s_media_mux);
    switch (attr_id) {
        case ESP_AVRC_MD_ATTR_TITLE:
            copyUtf8Truncated(s_media.title, sizeof(s_media.title), text);
            break;
        case ESP_AVRC_MD_ATTR_ARTIST:
            copyUtf8Truncated(s_media.artist, sizeof(s_media.artist), text);
            break;
        case ESP_AVRC_MD_ATTR_ALBUM:
            copyUtf8Truncated(s_media.album, sizeof(s_media.album), text);
            break;
        case ESP_AVRC_MD_ATTR_PLAYING_TIME:
            s_media.duration_ms = text
                ? static_cast<uint32_t>(std::strtoul(reinterpret_cast<const char*>(text), nullptr, 10))
                : 0U;
            break;
        default:
            break;
    }
    taskEXIT_CRITICAL(&s_media_mux);
    notifyMediaChanged();
}

void onAvrcPlayStatus(esp_avrc_playback_stat_t status) {
    taskENTER_CRITICAL(&s_media_mux);
    s_media.status = (static_cast<unsigned>(status) <= 4U)
        ? static_cast<MediaPlayStatus>(status)
        : MediaPlayStatus::Unknown;
    taskEXIT_CRITICAL(&s_media_mux);
    notifyMediaChanged();
}

void onAvrcPlayPos(uint32_t pos_ms) {
    if (pos_ms == 0xFFFFFFFFU) return; // "not available" per AVRCP spec
    taskENTER_CRITICAL(&s_media_mux);
    s_media.position_ms = pos_ms;
    taskEXIT_CRITICAL(&s_media_mux);
    notifyMediaChanged();
}

uint8_t avrcToPct(int avrc) {
    if (avrc <= 0) return 0;
    if (avrc >= 0x7F) return 100;
    return static_cast<uint8_t>((avrc * 100 + 63) / 0x7F);
}

void onAvrcVolumeChange(int avrc_volume) {
    taskENTER_CRITICAL(&s_media_mux);
    s_media.volume_pct = avrcToPct(avrc_volume);
    taskEXIT_CRITICAL(&s_media_mux);
    notifyMediaChanged();
}

void onAvrcTrackChange(uint8_t* /*id*/) {
    // The library automatically re-requests metadata after a track change.
    taskENTER_CRITICAL(&s_media_mux);
    s_media.title[0]  = '\0';
    s_media.artist[0] = '\0';
    s_media.album[0]  = '\0';
    s_media.duration_ms = 0;
    s_media.position_ms = 0;
    taskEXIT_CRITICAL(&s_media_mux);
    notifyMediaChanged();
}

/// Fallback for phones that do not send AVRCP play-status notifications.
void syncMediaStatusFromA2dp(bool streaming) {
    bool changed = false;
    taskENTER_CRITICAL(&s_media_mux);
    if (streaming && s_media.status != MediaPlayStatus::Playing) {
        s_media.status = MediaPlayStatus::Playing;
        changed = true;
    } else if (!streaming && s_media.status == MediaPlayStatus::Playing) {
        s_media.status = MediaPlayStatus::Paused;
        changed = true;
    }
    taskEXIT_CRITICAL(&s_media_mux);
    if (changed) notifyMediaChanged();
}

ActiveAudioSource computeEffectiveSource() {
#if !BOARD_HAS_ANALOG_INPUT
    return s_a2dp_playing.load(std::memory_order_relaxed)
        ? ActiveAudioSource::Bluetooth
        : ActiveAudioSource::None;
#else
    const auto mode = static_cast<AudioSourceMode>(s_source_mode.load(std::memory_order_relaxed));
    if (mode == AudioSourceMode::Bluetooth) {
        return s_a2dp_playing.load(std::memory_order_relaxed)
            ? ActiveAudioSource::Bluetooth
            : ActiveAudioSource::None;
    }
    if (mode == AudioSourceMode::Aux) {
        return ActiveAudioSource::Aux;
    }
    if (mode == AudioSourceMode::Mix) {
        return ActiveAudioSource::Mix;
    }
    // Auto mode: Bluetooth has priority when playing; fall back to AUX after holdoff
    if (s_a2dp_playing.load(std::memory_order_relaxed)) {
        return ActiveAudioSource::Bluetooth;
    }
    const int64_t stop_us = s_a2dp_stop_us.load(std::memory_order_relaxed);
    if (stop_us > 0 && (esp_timer_get_time() - stop_us) < kAutoAuxHoldoffUs) {
        return ActiveAudioSource::None;
    }
    return ActiveAudioSource::Aux;
#endif
}

uint8_t btVolumePct(); // defined after the A2DP sink

void updateActiveSourceState(ActiveAudioSource next) {
    const uint8_t prev = s_active_source.exchange(static_cast<uint8_t>(next), std::memory_order_relaxed);
    if (prev != static_cast<uint8_t>(next)) {
        ESP_LOGI(TAG, "Active audio source -> %s", ParameterManager::activeSourceToStr(next));
        if (s_src_notify_fn) {
            s_src_notify_fn(s_src_notify_ctx);
        }
    }
}

// Optional XLR line DAC: collect a pre-crossover block while the DSP mutex is
// held and send it after the main codec write. Zero-timeout TX keeps this path
// independent of the primary audio DMA; an underrun only affects the line DAC.
#if A2DP_DSP_ENABLE_LINE_OUT
class LineOut {
public:
    void begin() {
        pcm_ = static_cast<int16_t*>(std::malloc(kFrames * 2 * sizeof(int16_t)));
        if (!pcm_) {
            ESP_LOGW(TAG, "Line out PCM allocation failed");
            return;
        }
        i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_SLAVE);
        channel.dma_desc_num = 4;
        channel.dma_frame_num = 256;
        channel.auto_clear_after_cb = true;
        esp_err_t err = i2s_new_channel(&channel, &tx_, nullptr);
        if (err == ESP_OK) {
            i2s_std_config_t config = {};
            config.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(BOARD_AUDIO_SAMPLE_RATE);
            config.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
                I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
            config.gpio_cfg.mclk = I2S_GPIO_UNUSED;
            config.gpio_cfg.bclk = static_cast<gpio_num_t>(BOARD_I2S_BCK_GPIO);
            config.gpio_cfg.ws = static_cast<gpio_num_t>(BOARD_I2S_WS_GPIO);
            config.gpio_cfg.dout = static_cast<gpio_num_t>(BOARD_LINE_OUT_DOUT_GPIO);
            config.gpio_cfg.din = I2S_GPIO_UNUSED;
            err = i2s_channel_init_std_mode(tx_, &config);
            if (err == ESP_OK) err = i2s_channel_enable(tx_);
        }
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Line out disabled: %s", esp_err_to_name(err));
            if (tx_) i2s_del_channel(tx_);
            tx_ = nullptr;
            std::free(pcm_);
            pcm_ = nullptr;
            return;
        }
        ESP_LOGI(TAG, "Line out I2S1 slave, DOUT=%d, BCK=%d, WS=%d",
                 BOARD_LINE_OUT_DOUT_GPIO, BOARD_I2S_BCK_GPIO, BOARD_I2S_WS_GPIO);
    }

    void setFormat(const audio_tools::AudioInfo& info) {
        supported_ = info.channels == 2 && info.bits_per_sample == 16;
        // The slave follows the external I2S0 sample clock (44.1/48 kHz).
    }

    void capture(DynamicBassDSP* dsp) {
        if (dsp) dsp->setLineOutBuffer(tx_ && supported_ ? pcm_ : nullptr, kFrames);
    }

    void send(DynamicBassDSP* dsp) {
        if (!dsp) return;
        const size_t frames = dsp->lineOutFrames();
        dsp->setLineOutBuffer(nullptr, 0);
        if (frames) write(frames);
    }

    void silence(size_t frames) {
        if (!tx_ || !supported_) return;
        frames = std::min(frames, kFrames);
        std::memset(pcm_, 0, frames * 2 * sizeof(int16_t));
        write(frames);
    }

private:
    void write(size_t frames) {
        if (!tx_ || !supported_) return;
        size_t written = 0;
        const esp_err_t err = i2s_channel_write(tx_, pcm_, frames * 2 * sizeof(int16_t),
                                                &written, 0);
        if (err != ESP_OK && err != ESP_ERR_TIMEOUT) {
            ESP_LOGW(TAG, "Line out DMA disabled: %s", esp_err_to_name(err));
            i2s_channel_disable(tx_);
            i2s_del_channel(tx_);
            tx_ = nullptr;
            std::free(pcm_);
            pcm_ = nullptr;
        }
    }

    static constexpr size_t kFrames = 512; // A2DP maximum 2048-byte PCM block.
    i2s_chan_handle_t tx_ = nullptr;
    int16_t* pcm_ = nullptr;
    bool supported_ = true;
};
#else
class LineOut {
public:
    void begin() {}
    void setFormat(const audio_tools::AudioInfo&) {}
    void capture(DynamicBassDSP*) {}
    void send(DynamicBassDSP*) {}
    void silence(size_t) {}
};
#endif
LineOut s_line_out;

/**
 * @brief Extends FaustStream<DynamicBassDSP> for shared BT A2DP + AUX I2S RX
 * routing, thread-safe DSP access, and dynamic sample-rate switches.
 */
class DynamicBassFaustStream : public audio_tools::FaustStream<DynamicBassDSP> {
public:
    DynamicBassFaustStream(audio_tools::I2SStream& out)
        : audio_tools::FaustStream<DynamicBassDSP>(out, true), i2s_out_(&out) {}

    bool begin(audio_tools::AudioInfo info) {
        const bool ok = audio_tools::FaustStream<DynamicBassDSP>::begin(info);
        if (ok) {
            audio_tools::AudioStream::setAudioInfo(info);
        }
        return ok;
    }

    bool begin() override {
        if (p_dsp == nullptr) {
            return begin(this->cfg);
        }
        is_read = true;
        is_write = true;
        if (i2s_out_ && !i2s_out_->isActive()) {
            i2s_out_->begin();
        }
        return true;
    }

    void end() override {
        // Called by BluetoothA2DPOutputAudioTools when A2DP suspends/pauses.
        // Only clear DSP state if Bluetooth was owning the pipeline; never flush I2S
        // while AUX is active.
        if (s_dsp_mutex && xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
            if (p_dsp != nullptr &&
                s_active_source.load(std::memory_order_relaxed) == static_cast<uint8_t>(ActiveAudioSource::Bluetooth)) {
                p_dsp->instanceClear();
            }
            xSemaphoreGive(s_dsp_mutex);
        }
    }

    size_t write(const uint8_t* data, size_t len) override {
        // Called by BluetoothA2DPSinkQueued's BtI2STask on Core 1
        const ActiveAudioSource eff = computeEffectiveSource();
        if (eff == ActiveAudioSource::Mix) {
            s_last_bt_mix_write_us.store(esp_timer_get_time(), std::memory_order_relaxed);
            return processMixBtBlock(data, len);
        }
        if (eff != ActiveAudioSource::Bluetooth) {
            // Silently drain A2DP frames when AUX is forced or active
            return len;
        }
        return processLocked(ActiveAudioSource::Bluetooth, data, len);
    }

    size_t processAuxBlock(const uint8_t* data, size_t len) {
        return processLocked(ActiveAudioSource::Aux, data, len);
    }

    size_t processMixBtBlock(const uint8_t* bt_data, size_t len) {
        return processMixLocked(bt_data, len, true);
    }

    size_t processMixAuxOnlyBlock(const uint8_t* aux_data, size_t len) {
        return processMixLocked(aux_data, len, false);
    }

    audio_tools::AudioInfo audioInfo() override {
        return this->cfg;
    }

    void setAudioInfo(audio_tools::AudioInfo newInfo) override {
        if (newInfo.sample_rate <= 0) return;

        const bool changed = (newInfo.sample_rate != this->cfg.sample_rate) ||
                             (newInfo.channels != this->cfg.channels) ||
                             (newInfo.bits_per_sample != this->cfg.bits_per_sample);
        if (!changed) return;

        ESP_LOGI(TAG, "Updating audio format: %d Hz, %d ch, %d bit",
                 static_cast<int>(newInfo.sample_rate),
                 static_cast<int>(newInfo.channels),
                 static_cast<int>(newInfo.bits_per_sample));

        if (s_dsp_mutex) xSemaphoreTake(s_dsp_mutex, portMAX_DELAY);

        this->cfg = newInfo;
        audio_tools::AudioStream::setAudioInfo(newInfo);
        this->bytes_per_sample = newInfo.bits_per_sample / 8;
        this->bytes_per_frame = this->bytes_per_sample * newInfo.channels;
        this->float_to_int_factor = audio_tools::NumberConverter::maxValue(newInfo.bits_per_sample);

        if (p_dsp != nullptr) {
            p_dsp->instanceConstants(newInfo.sample_rate);
            p_dsp->instanceClear();
        }
        if (i2s_out_) {
            i2s_out_->setAudioInfo(newInfo);
        }
        s_line_out.setFormat(newInfo);

        if (s_dsp_mutex) xSemaphoreGive(s_dsp_mutex);
    }

private:
    size_t processLocked(ActiveAudioSource owner, const uint8_t* data, size_t len) {
        if (!data || len == 0) return 0;
        // DSP busy (chime / tone own the I2S output): drop the block. Never return 0 here:
        // BluetoothA2DPSinkQueued then skips vRingbufferReturnItem and its ring buffer stays stuck.
        if (s_dsp_mutex && xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
            return len;
        }

        const uint8_t prev = s_active_source.load(std::memory_order_relaxed);
        if (prev != static_cast<uint8_t>(owner)) {
            if (p_dsp != nullptr) {
                p_dsp->instanceClear();
            }
            updateActiveSourceState(owner);
        }
        if (p_dsp != nullptr) {
            p_dsp->setInputIsBt(owner == ActiveAudioSource::Bluetooth);
            p_dsp->setBtVolumePct(btVolumePct());
        }

        s_line_out.capture(static_cast<DynamicBassDSP*>(p_dsp));
        const size_t written = audio_tools::FaustStream<DynamicBassDSP>::write(data, len);
        s_line_out.send(static_cast<DynamicBassDSP*>(p_dsp));
        if (s_dsp_mutex) xSemaphoreGive(s_dsp_mutex);
        return written;
    }

    size_t processMixLocked(const uint8_t* data, size_t len, bool is_bt_source) {
        if (!data || len == 0) return 0;
        const size_t bytes_per_frame = sizeof(int16_t) * 2U;
        const size_t total_frames = len / bytes_per_frame;
        if (total_frames == 0) return len;

        if (s_dsp_mutex && xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
            return len; // dropped, see processLocked()
        }

        const uint8_t prev = s_active_source.load(std::memory_order_relaxed);
        if (prev != static_cast<uint8_t>(ActiveAudioSource::Mix)) {
            if (p_dsp != nullptr) {
                p_dsp->instanceClear();
            }
            updateActiveSourceState(ActiveAudioSource::Mix);
        }
        if (p_dsp != nullptr) {
            p_dsp->setBtVolumePct(btVolumePct());
        }

        constexpr size_t kChunkFrames = 256;
        int16_t aux_chunk[kChunkFrames * 2U];
        int16_t out_chunk[kChunkFrames * 2U];
        const auto* src_pcm = reinterpret_cast<const int16_t*>(data);

        size_t pos = 0;
        while (pos < total_frames) {
            const size_t n = std::min(kChunkFrames, total_frames - pos);
            const int16_t* chunk_ptr = src_pcm + pos * 2U;
            if (p_dsp != nullptr) {
                s_line_out.capture(static_cast<DynamicBassDSP*>(p_dsp));
                if (is_bt_source) {
                    s_aux_mix_ring.pop(aux_chunk, n);
                    p_dsp->processMixInt16(static_cast<int>(n), chunk_ptr, aux_chunk, out_chunk);
                } else {
                    p_dsp->processMixInt16(static_cast<int>(n), nullptr, chunk_ptr, out_chunk);
                }
            } else {
                std::memcpy(out_chunk, chunk_ptr, n * bytes_per_frame);
            }
            if (i2s_out_) {
                i2s_out_->write(reinterpret_cast<const uint8_t*>(out_chunk), n * bytes_per_frame);
            }
            s_line_out.send(static_cast<DynamicBassDSP*>(p_dsp));
            pos += n;
        }

        if (s_dsp_mutex) xSemaphoreGive(s_dsp_mutex);
        return total_frames * bytes_per_frame;
    }

    audio_tools::I2SStream* i2s_out_ = nullptr;
};

audio_tools::I2SStream s_i2s;
DynamicBassFaustStream s_faust(s_i2s);
std::atomic<DynamicBassDSP*> s_dsp_ptr{nullptr};

// -----------------------------------------------------------------------------
// System chimes (boot / shutdown / BT connect / disconnect / pairing)
// -----------------------------------------------------------------------------
std::atomic<bool>    s_sounds_enabled{A2DP_DSP_ENABLE_SYSTEM_SOUNDS != 0};
std::atomic<uint8_t> s_sounds_vol{BOARD_SYSTEM_SOUND_DEFAULT_VOL};
std::atomic<bool>    s_a2dp_was_connected{false};
std::atomic<int64_t> s_last_pair_sound_us{0};
QueueHandle_t s_sound_queue = nullptr;
TaskHandle_t  s_sound_task = nullptr;
int16_t s_sound_pcm[128 * 2]; // guarded by s_dsp_mutex

bool renderSystemSoundLocked(SystemSound snd) {
    const uint8_t vol = s_sounds_vol.load(std::memory_order_relaxed);
    if (!s_sounds_enabled.load(std::memory_order_relaxed) || vol == 0 || s_dsp_mutex == nullptr) {
        return false;
    }
    if (xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        return false;
    }
    int fs = s_faust.audioInfo().sample_rate;
    if (fs <= 0) fs = BOARD_AUDIO_SAMPLE_RATE;

    SystemSoundRenderer r;
    r.reset(snd, fs, vol);
    auto* dsp = s_dsp_ptr.load(std::memory_order_acquire);
    size_t n;
    // Longest wait between two I2S writes: above ~35 ms (6x256-frame DMA) the chime underruns (crackle)
    int64_t prev_us = esp_timer_get_time(), max_gap_us = 0;
    while ((n = r.render(s_sound_pcm, 128)) > 0) {
        s_line_out.capture(dsp);
        if (dsp) dsp->outputStageInt16(s_sound_pcm, static_cast<int>(n));
        s_i2s.write(reinterpret_cast<const uint8_t*>(s_sound_pcm), n * sizeof(int16_t) * 2U);
        s_line_out.send(dsp);
        const int64_t now_us = esp_timer_get_time();
        max_gap_us = std::max(max_gap_us, now_us - prev_us);
        prev_us = now_us;
    }
    // Flush DMA with silence so the chime tail is never cut or repeated
    std::memset(s_sound_pcm, 0, sizeof(s_sound_pcm));
    for (int i = 0; i < 2; ++i) {
        s_i2s.write(reinterpret_cast<const uint8_t*>(s_sound_pcm), sizeof(s_sound_pcm));
        s_line_out.silence(128);
    }
    xSemaphoreGive(s_dsp_mutex);
    ESP_LOGI(TAG, "Played system sound: %s (vol=%u%%, max gap %u ms)", systemSoundToStr(snd),
             static_cast<unsigned>(vol), static_cast<unsigned>(max_gap_us / 1000));
    return true;
}

/// Non-blocking: safe to call from the Bluedroid task.
void queueSystemSound(SystemSound snd) {
    if (s_sound_queue && s_sounds_enabled.load(std::memory_order_relaxed) &&
        s_sounds_vol.load(std::memory_order_relaxed) > 0) {
        const uint8_t id = static_cast<uint8_t>(snd);
        xQueueSend(s_sound_queue, &id, 0);
    }
}

void sysSoundTask(void* /*arg*/) {
    uint8_t id = 0;
    for (;;) {
        if (xQueueReceive(s_sound_queue, &id, portMAX_DELAY) == pdTRUE &&
            id < static_cast<uint8_t>(SystemSound::Count)) {
            renderSystemSoundLocked(static_cast<SystemSound>(id));
        }
    }
}

void onGapPairingEvent(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* param) {
    const int64_t now = esp_timer_get_time();
    switch (event) {
        case ESP_BT_GAP_CFM_REQ_EVT:
        case ESP_BT_GAP_PIN_REQ_EVT:
        case ESP_BT_GAP_KEY_NOTIF_EVT:
            s_last_pair_sound_us.store(now, std::memory_order_relaxed);
            queueSystemSound(SystemSound::Pairing);
            break;
        case ESP_BT_GAP_AUTH_CMPL_EVT:
            // Skip if the SSP request already chimed less than 5 s ago
            if (param && param->auth_cmpl.stat == ESP_BT_STATUS_SUCCESS &&
                (now - s_last_pair_sound_us.load(std::memory_order_relaxed)) > 5000000LL) {
                s_last_pair_sound_us.store(now, std::memory_order_relaxed);
                queueSystemSound(SystemSound::Pairing);
            }
            break;
        default:
            break;
    }
}

class VoltiA2dpSink : public BluetoothA2DPSinkQueued {
protected:
    void app_gap_callback(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t* param) override {
        BluetoothA2DPSinkQueued::app_gap_callback(event, param);
        onGapPairingEvent(event, param);
    }
};
VoltiA2dpSink s_a2dp_sink;

#if CONFIG_BT_A2DP_USE_EXTERNAL_CODEC
audio_tools::SBCDecoder s_sbc_decoder;
A2DPDecoderSBC s_a2dp_sbc(s_sbc_decoder);
audio_tools::AACDecoderHelix s_aac_decoder;
A2DPDecoderAAC s_a2dp_aac(s_aac_decoder);
#endif

uint8_t btVolumePct() {
    return avrcToPct(s_a2dp_sink.get_volume());
}

void onConnectionStateChanged(esp_a2d_connection_state_t state, void* /*ctx*/) {
    ESP_LOGI(TAG, "A2DP connection state: %s", s_a2dp_sink.to_str(state));
    if (state == ESP_A2D_CONNECTION_STATE_CONNECTED) {
        if (!s_a2dp_was_connected.exchange(true, std::memory_order_relaxed)) {
            queueSystemSound(SystemSound::Connect);
        }
    } else if (state == ESP_A2D_CONNECTION_STATE_DISCONNECTED) {
        s_a2dp_playing.store(false, std::memory_order_relaxed);
        s_a2dp_stop_us.store(0, std::memory_order_relaxed); // Immediate AUX fallback on disconnect
        // Only chime if we were really connected (no false chime on failed auto-reconnect)
        if (s_a2dp_was_connected.exchange(false, std::memory_order_relaxed)) {
            queueSystemSound(SystemSound::Disconnect);
        }
    }
}

void onAudioStateChanged(esp_a2d_audio_state_t state, void* /*ctx*/) {
    ESP_LOGI(TAG, "A2DP audio state: %s", s_a2dp_sink.to_str(state));
    syncMediaStatusFromA2dp(state == ESP_A2D_AUDIO_STATE_STARTED);
    if (state == ESP_A2D_AUDIO_STATE_STARTED) {
        s_a2dp_playing.store(true, std::memory_order_relaxed);
        s_a2dp_stop_us.store(0, std::memory_order_relaxed);
    } else {
        s_a2dp_playing.store(false, std::memory_order_relaxed);
        s_a2dp_stop_us.store(esp_timer_get_time(), std::memory_order_relaxed);
        if (computeEffectiveSource() == ActiveAudioSource::None) {
            updateActiveSourceState(ActiveAudioSource::None);
        }
    }
}

#if BOARD_HAS_ANALOG_INPUT
void auxAudioTask(void* /*arg*/) {
    constexpr size_t kMixFrames = 128; // ~2.9 ms at 44.1 kHz
    constexpr size_t kAuxFrames = 256; // ~5.8 ms at 44.1 kHz
    constexpr size_t kFrameBytes = BOARD_AUDIO_CHANNELS * (BOARD_AUDIO_BITS_PER_SAMPLE / 8);
    uint8_t buf[kAuxFrames * kFrameBytes];

    ESP_LOGI(TAG, "AuxAudioTask started on Core %d", BOARD_AUDIO_DSP_TASK_CORE);

    for (;;) {
        const ActiveAudioSource eff = computeEffectiveSource();
        if (eff == ActiveAudioSource::Mix) {
            const size_t n = s_i2s.readBytes(buf, kMixFrames * kFrameBytes);
            if (n == 0) {
                vTaskDelay(pdMS_TO_TICKS(5));
                continue;
            }
            if (computeEffectiveSource() != ActiveAudioSource::Mix) {
                continue;
            }
            const int64_t now_us = esp_timer_get_time();
            const int64_t last_bt_us = s_last_bt_mix_write_us.load(std::memory_order_relaxed);
            const bool bt_active = s_a2dp_playing.load(std::memory_order_relaxed) &&
                                   (last_bt_us > 0) && ((now_us - last_bt_us) < 80000);
            if (bt_active) {
                s_aux_mix_ring.push(reinterpret_cast<const int16_t*>(buf), n / kFrameBytes);
            } else {
                s_aux_mix_ring.clear();
                s_faust.processMixAuxOnlyBlock(buf, n);
            }
            continue;
        }

        if (eff != ActiveAudioSource::Aux) {
            if (eff == ActiveAudioSource::None &&
                s_active_source.load(std::memory_order_relaxed) != static_cast<uint8_t>(ActiveAudioSource::None)) {
                updateActiveSourceState(ActiveAudioSource::None);
            }
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        const size_t n = s_i2s.readBytes(buf, kAuxFrames * kFrameBytes);
        if (n == 0) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }

        // Re-check after blocking I2S RX read in case BT started playing
        if (computeEffectiveSource() == ActiveAudioSource::Aux) {
            s_faust.processAuxBlock(buf, n);
        }
    }
}
#endif

} // namespace

bool AudioPipeline::initBluetooth(bool dual_mode) {
#if defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S31)
    esp_bt_controller_status_t ctrl_status = esp_bt_controller_get_status();
    if (ctrl_status == ESP_BT_CONTROLLER_STATUS_IDLE) {
#if defined(CONFIG_IDF_TARGET_ESP32)
        if (!dual_mode) {
            esp_bt_controller_mem_release(ESP_BT_MODE_BLE);
        }
#endif
        esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
#if defined(CONFIG_IDF_TARGET_ESP32)
        bt_cfg.mode = dual_mode ? ESP_BT_MODE_BTDM : ESP_BT_MODE_CLASSIC_BT;
#endif
        esp_err_t err = esp_bt_controller_init(&bt_cfg);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_bt_controller_init failed: %s", esp_err_to_name(err));
            return false;
        }
    }

    if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED) {
#if defined(CONFIG_IDF_TARGET_ESP32)
        const esp_bt_mode_t mode = dual_mode ? ESP_BT_MODE_BTDM : ESP_BT_MODE_CLASSIC_BT;
#else
        const esp_bt_mode_t mode = ESP_BT_MODE_BTDM;
#endif
        esp_err_t err = esp_bt_controller_enable(mode);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_bt_controller_enable failed: %s", esp_err_to_name(err));
            return false;
        }
#if defined(CONFIG_IDF_TARGET_ESP32)
        // Limit Classic TX power to -3..0 dBm to prevent 3.3V RF calibration brownouts
        esp_bredr_tx_power_set(ESP_PWR_LVL_N3, ESP_PWR_LVL_N0);
#endif
    }

    esp_bluedroid_status_t bd_status = esp_bluedroid_get_status();
    if (bd_status == ESP_BLUEDROID_STATUS_UNINITIALIZED) {
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 2, 1)
        esp_bluedroid_config_t bd_cfg = BT_BLUEDROID_INIT_CONFIG_DEFAULT();
        bd_cfg.ssp_en = true;
        esp_err_t err = esp_bluedroid_init_with_cfg(&bd_cfg);
#else
        esp_err_t err = esp_bluedroid_init();
#endif
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_bluedroid_init failed: %s", esp_err_to_name(err));
            return false;
        }
    }

    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED) {
        esp_err_t err = esp_bluedroid_enable();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_bluedroid_enable failed: %s", esp_err_to_name(err));
            return false;
        }
    }

    ESP_LOGI(TAG, "%s initialized",
             dual_mode ? "Bluetooth Dual-Mode (A2DP + BLE)"
                       : "Bluetooth Classic-Only (A2DP, BLE disabled)");
    return true;
#else
    (void)dual_mode;
    return false;
#endif
}

bool AudioPipeline::begin(const char* device_name, bool dual_mode) {
    if (device_name && device_name[0] != '\0') {
        std::strncpy(s_a2dp_name, device_name, sizeof(s_a2dp_name) - 1);
        s_a2dp_name[sizeof(s_a2dp_name) - 1] = '\0';
    }
    if (s_dsp_mutex == nullptr) {
        s_dsp_mutex = xSemaphoreCreateMutex();
    }

    // 1. Configure I2S (Full-Duplex RXTX when analog input is enabled, else TX only)
#if BOARD_HAS_ANALOG_INPUT
    auto i2s_cfg = s_i2s.defaultConfig(audio_tools::RXTX_MODE);
    i2s_cfg.pin_data_rx     = BOARD_I2S_DIN_GPIO;
    i2s_cfg.mclk_multiple   = I2S_MCLK_MULTIPLE_256;
#else
    auto i2s_cfg = s_i2s.defaultConfig(audio_tools::TX_MODE);
#endif
    i2s_cfg.port_no         = BOARD_I2S_PORT;
    i2s_cfg.pin_bck         = BOARD_I2S_BCK_GPIO;
    i2s_cfg.pin_ws          = BOARD_I2S_WS_GPIO;
    i2s_cfg.pin_data        = BOARD_I2S_DOUT_GPIO;
    i2s_cfg.pin_mck         = BOARD_I2S_MCLK_GPIO;
    i2s_cfg.sample_rate     = BOARD_AUDIO_SAMPLE_RATE;
    i2s_cfg.channels        = BOARD_AUDIO_CHANNELS;
    i2s_cfg.bits_per_sample = BOARD_AUDIO_BITS_PER_SAMPLE;
    i2s_cfg.i2s_format      = audio_tools::I2S_STD_FORMAT;
    i2s_cfg.buffer_count    = 6;
    i2s_cfg.buffer_size     = 256;
    i2s_cfg.auto_clear      = true;

    if (!s_i2s.begin(i2s_cfg)) {
        ESP_LOGE(TAG, "I2SStream::begin failed");
        return false;
    }

    // 2. Initialize ES8388 AFTER I2S starts so MCLK is already ticking
#if BOARD_CODEC_TYPE == BOARD_CODEC_ES8388
    CodecConfig initial_codec = {};
    initial_codec.input_sel   = BOARD_ES8388_DEFAULT_IN;
    initial_codec.pga_gain_db = BOARD_ES8388_DEFAULT_PGA;
    initial_codec.output_sel  = BOARD_ES8388_DEFAULT_OUT;
    initial_codec.volume_pct  = BOARD_ES8388_DEFAULT_VOL;
    initial_codec.mute        = (BOARD_ES8388_DEFAULT_MUTE != 0);
    initial_codec.mic_bias    = (BOARD_ES8388_DEFAULT_MICBIAS != 0);
    if (!s_es8388.begin(initial_codec)) {
        ESP_LOGW(TAG, "ES8388 init failed (continuing; check I2C wiring)");
    }
#endif

    // 3. Configure FaustStream<DynamicBassDSP> -> I2SStream
    auto faust_cfg = s_faust.defaultConfig();
    faust_cfg.sample_rate     = BOARD_AUDIO_SAMPLE_RATE;
    faust_cfg.channels        = BOARD_AUDIO_CHANNELS;
    faust_cfg.bits_per_sample = BOARD_AUDIO_BITS_PER_SAMPLE;
    if (!s_faust.begin(faust_cfg)) {
        ESP_LOGE(TAG, "FaustStream::begin failed");
        return false;
    }
    s_dsp_ptr.store(static_cast<DynamicBassDSP*>(s_faust.getDSP()), std::memory_order_release);

    // 3b. System chime task, on the DSP core: on Core 0 Bluedroid (and its log bursts at connect)
    //     delayed the chime's I2S writes by up to 16 ms, close to the 35 ms DMA underrun limit
    if (s_sound_task == nullptr) {
        s_sound_queue = xQueueCreate(4, sizeof(uint8_t));
        if (!s_sound_queue ||
            xTaskCreatePinnedToCore(sysSoundTask, "SysSound", BOARD_SYSTEM_SOUND_TASK_STACK,
                                    nullptr, 4, &s_sound_task, BOARD_AUDIO_DSP_TASK_CORE) != pdPASS) {
            ESP_LOGW(TAG, "System sound task failed to start");
        }
    }

    // 4. Configure & start A2DP Sink Queued on DSP core (Core 1)
#if defined(CONFIG_IDF_TARGET_ESP32)
    s_a2dp_sink.set_default_bt_mode(dual_mode ? ESP_BT_MODE_BTDM : ESP_BT_MODE_CLASSIC_BT);
#else
    (void)dual_mode;
    s_a2dp_sink.set_default_bt_mode(ESP_BT_MODE_BTDM);
#endif
    s_a2dp_sink.set_task_core(BOARD_AUDIO_DSP_TASK_CORE);
    s_a2dp_sink.set_i2s_stack_size(BOARD_AUDIO_I2S_TASK_STACK);
    s_a2dp_sink.set_i2s_ringbuffer_size(BOARD_AUDIO_I2S_RINGBUF_BYTES);
    s_a2dp_sink.set_i2s_write_size_upto(2048);
    s_a2dp_sink.set_auto_reconnect(true);
    s_a2dp_sink.set_on_connection_state_changed(onConnectionStateChanged, nullptr);
    s_a2dp_sink.set_on_audio_state_changed(onAudioStateChanged, nullptr);
    s_a2dp_sink.set_output(s_faust);
#if CONFIG_BT_A2DP_USE_EXTERNAL_CODEC
    // SBC first (mandatory endpoint), then AAC: the phone picks AAC when it supports it.
    // The Helix AAC decoder needs ~40-60 KB of RAM: without PSRAM only ~17 KB remain once a
    // phone is connected, its begin() fails and the stream stays silent (proto V1, D0WD).
    // Only advertise AAC when PSRAM is available, so the phone falls back to SBC otherwise.
    s_a2dp_sink.add_decoder(s_a2dp_sbc);
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0) {
        s_a2dp_sink.add_decoder(s_a2dp_aac);
        ESP_LOGI(TAG, "A2DP codecs: SBC + AAC (PSRAM available)");
    } else {
        ESP_LOGI(TAG, "A2DP codecs: SBC only (no PSRAM for the AAC decoder)");
    }
#endif

    // AVRCP Controller: transport commands + track metadata + playback status
    s_a2dp_sink.set_avrc_metadata_attribute_mask(
        ESP_AVRC_MD_ATTR_TITLE | ESP_AVRC_MD_ATTR_ARTIST |
        ESP_AVRC_MD_ATTR_ALBUM | ESP_AVRC_MD_ATTR_PLAYING_TIME);
    s_a2dp_sink.set_avrc_connection_state_callback(onAvrcConnectionState);
    s_a2dp_sink.set_avrc_metadata_callback(onAvrcMetadata);
    s_a2dp_sink.set_avrc_rn_playstatus_callback(onAvrcPlayStatus);
    s_a2dp_sink.set_avrc_rn_play_pos_callback(onAvrcPlayPos, kAvrcPlayPosIntervalS);
    s_a2dp_sink.set_avrc_rn_track_change_callback(onAvrcTrackChange);
    s_a2dp_sink.set_avrc_rn_volumechange(onAvrcVolumeChange);

    s_a2dp_sink.start(s_a2dp_name);

    // 5. Start Analog AUX I2S RX task on Core 1
#if BOARD_HAS_ANALOG_INPUT
    BaseType_t aux_ok = xTaskCreatePinnedToCore(
        auxAudioTask, "AuxAudioTask", BOARD_AUDIO_AUX_TASK_STACK, nullptr,
        configMAX_PRIORITIES - 4, nullptr, BOARD_AUDIO_DSP_TASK_CORE);
    if (aux_ok != pdPASS) {
        ESP_LOGE(TAG, "Failed to start AuxAudioTask");
        return false;
    }
#endif

    // Allocate the optional DAC after the primary path and its tasks are ready.
    if (s_dsp_mutex) xSemaphoreTake(s_dsp_mutex, portMAX_DELAY);
    s_line_out.begin();
    if (s_dsp_mutex) xSemaphoreGive(s_dsp_mutex);

    ESP_LOGI(TAG, "AudioPipeline started (A2DP='%s', MCLK=%d BCK=%d WS=%d DOUT=%d DIN=%d, Core=%d)",
             s_a2dp_name,
             BOARD_I2S_MCLK_GPIO, BOARD_I2S_BCK_GPIO, BOARD_I2S_WS_GPIO,
             BOARD_I2S_DOUT_GPIO, BOARD_HAS_ANALOG_INPUT ? BOARD_I2S_DIN_GPIO : -1,
             BOARD_AUDIO_DSP_TASK_CORE);
    return true;
}

bool AudioPipeline::playTestTone(uint32_t freq_hz, uint32_t duration_ms) {
    if (freq_hz < 50U) freq_hz = 50U;
    if (freq_hz > 16000U) freq_hz = 16000U;
    if (duration_ms < 100U) duration_ms = 100U;
    if (duration_ms > 5000U) duration_ms = 5000U;

    if (s_dsp_mutex && xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(500)) != pdTRUE) {
        return false;
    }

    int fs = s_faust.audioInfo().sample_rate;
    if (fs <= 0) fs = BOARD_AUDIO_SAMPLE_RATE;

    const uint32_t total_frames = static_cast<uint32_t>((static_cast<uint64_t>(fs) * duration_ms) / 1000ULL);
    constexpr uint32_t kChunkFrames = 256;
    int16_t pcm[kChunkFrames * 2];

    const double phase_inc = (2.0 * M_PI * static_cast<double>(freq_hz)) / static_cast<double>(fs);
    double phase = 0.0;
    constexpr double kAmp = 16384.0; // -6 dBFS stereo sine
    auto* dsp = s_dsp_ptr.load(std::memory_order_acquire);

    uint32_t sent = 0;
    while (sent < total_frames) {
        const uint32_t n = std::min(kChunkFrames, total_frames - sent);
        for (uint32_t i = 0; i < n; ++i) {
            const int16_t sample = static_cast<int16_t>(std::sin(phase) * kAmp);
            pcm[i * 2] = sample;
            pcm[i * 2 + 1] = sample;
            phase += phase_inc;
            if (phase >= 2.0 * M_PI) phase -= 2.0 * M_PI;
        }
        s_line_out.capture(dsp);
        if (dsp) dsp->outputStageInt16(pcm, static_cast<int>(n));
        s_i2s.write(reinterpret_cast<const uint8_t*>(pcm), n * sizeof(int16_t) * 2U);
        s_line_out.send(dsp);
        sent += n;
    }

    std::memset(pcm, 0, sizeof(pcm));
    s_i2s.write(reinterpret_cast<const uint8_t*>(pcm), sizeof(pcm));
    s_line_out.silence(kChunkFrames);

    if (s_dsp_mutex) xSemaphoreGive(s_dsp_mutex);
    ESP_LOGI(TAG, "Played diagnostic tone: %lu Hz for %lu ms (%d Hz sample rate)",
             static_cast<unsigned long>(freq_hz),
             static_cast<unsigned long>(duration_ms), fs);
    return true;
}

bool AudioPipeline::playSystemSound(SystemSound snd, bool sync) {
    if (!s_sounds_enabled.load(std::memory_order_relaxed) ||
        s_sounds_vol.load(std::memory_order_relaxed) == 0) {
        return false;
    }
    if (sync) {
        if (s_sound_queue) xQueueReset(s_sound_queue);
        return renderSystemSoundLocked(snd);
    }
    if (!s_sound_queue) return false;
    const uint8_t id = static_cast<uint8_t>(snd);
    return xQueueSend(s_sound_queue, &id, 0) == pdTRUE;
}

void AudioPipeline::setSystemSoundsConfig(bool enabled, uint8_t volume_pct) {
    if (volume_pct > 100) volume_pct = 100;
    s_sounds_enabled.store(enabled, std::memory_order_relaxed);
    s_sounds_vol.store(volume_pct, std::memory_order_relaxed);
}

bool AudioPipeline::dumpCodecRegs(std::string& out) {
#if BOARD_CODEC_TYPE == BOARD_CODEC_ES8388
    return s_es8388.dumpRegs(out);
#else
    out = "Codec is PCM I2S (no I2C registers)";
    return false;
#endif
}

bool AudioPipeline::setDspParam(const char* label, float value) {
    return s_faust.setLabelValue(label, value);
}

void AudioPipeline::setEqMode(uint8_t mode) {
    if (s_dsp_mutex && xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        auto* dsp = static_cast<DynamicBassDSP*>(s_faust.getDSP());
        if (dsp) dsp->setEqMode(mode);
        xSemaphoreGive(s_dsp_mutex);
    }
}

void AudioPipeline::setCalEnabled(bool enabled) {
    if (s_dsp_mutex && xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        auto* dsp = static_cast<DynamicBassDSP*>(s_faust.getDSP());
        if (dsp) dsp->setCalEnabled(enabled);
        xSemaphoreGive(s_dsp_mutex);
    }
}

void AudioPipeline::setPeqBand(bool is_cal, size_t idx, const PeqBandConfig& cfg) {
    if (s_dsp_mutex && xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        auto* dsp = static_cast<DynamicBassDSP*>(s_faust.getDSP());
        if (dsp) dsp->setPeqBand(is_cal, idx, cfg);
        xSemaphoreGive(s_dsp_mutex);
    }
}

void AudioPipeline::resetPeqBank(bool is_cal) {
    if (s_dsp_mutex && xSemaphoreTake(s_dsp_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        auto* dsp = static_cast<DynamicBassDSP*>(s_faust.getDSP());
        if (dsp) dsp->resetPeqBank(is_cal);
        xSemaphoreGive(s_dsp_mutex);
    }
}

void AudioPipeline::setSourceMode(AudioSourceMode mode) {
    const uint8_t prev = s_source_mode.exchange(static_cast<uint8_t>(mode), std::memory_order_relaxed);
    if (prev == static_cast<uint8_t>(AudioSourceMode::Mix) ||
        mode == AudioSourceMode::Mix) {
        s_aux_mix_ring.clear();
        s_last_bt_mix_write_us.store(0, std::memory_order_relaxed);
    }
    const ActiveAudioSource eff = computeEffectiveSource();
    if (eff == ActiveAudioSource::None) {
        updateActiveSourceState(ActiveAudioSource::None);
    }
}

void AudioPipeline::setCodecConfig(const CodecConfig& cfg) {
#if BOARD_CODEC_TYPE == BOARD_CODEC_ES8388
    if (s_es8388.isInitialized()) {
        s_es8388.applyConfig(cfg);
    }
#else
    (void)cfg;
#endif
}

void AudioPipeline::setDeviceName(const char* name) {
    if (!name || name[0] == '\0') return;
    std::strncpy(s_a2dp_name, name, sizeof(s_a2dp_name) - 1);
    s_a2dp_name[sizeof(s_a2dp_name) - 1] = '\0';
    esp_bt_gap_set_device_name(s_a2dp_name);
    ESP_LOGI(TAG, "A2DP GAP device name -> '%s'", s_a2dp_name);
}

void AudioPipeline::setSourceChangeNotifyCallback(SourceChangeFn fn, void* ctx) {
    s_src_notify_fn = fn;
    s_src_notify_ctx = ctx;
}

void AudioPipeline::setMediaChangeNotifyCallback(SourceChangeFn fn, void* ctx) {
    s_media_notify_fn = fn;
    s_media_notify_ctx = ctx;
}

bool AudioPipeline::mediaCommand(MediaCommand cmd) {
    if (!s_a2dp_sink.is_avrc_connected()) {
        return false;
    }
    switch (cmd) {
        case MediaCommand::Play:     s_a2dp_sink.play();     break;
        case MediaCommand::Pause:    s_a2dp_sink.pause();    break;
        case MediaCommand::Next:     s_a2dp_sink.next();     break;
        case MediaCommand::Previous: s_a2dp_sink.previous(); break;
        case MediaCommand::Stop:     s_a2dp_sink.stop();     break;
        case MediaCommand::Toggle: {
            taskENTER_CRITICAL(&s_media_mux);
            const bool playing = (s_media.status == MediaPlayStatus::Playing);
            taskEXIT_CRITICAL(&s_media_mux);
            if (playing) s_a2dp_sink.pause();
            else         s_a2dp_sink.play();
            break;
        }
        default:
            return false;
    }
    return true;
}

MediaInfo AudioPipeline::mediaInfo() const {
    MediaInfo copy;
    taskENTER_CRITICAL(&s_media_mux);
    copy = s_media;
    taskEXIT_CRITICAL(&s_media_mux);
    copy.volume_pct = avrcToPct(s_a2dp_sink.get_volume());
#if CONFIG_BT_A2DP_USE_EXTERNAL_CODEC
    // Negotiated codec (not the opened decoder: it is empty when its begin() failed)
    copy.aac = s_a2dp_sink.get_audio_type() == ESP_A2D_MCT_M24;
#endif
    return copy;
}

bool AudioPipeline::setAvrcVolumePct(uint8_t pct) {
    if (pct > 100) pct = 100;
    const uint8_t avrc = static_cast<uint8_t>((static_cast<unsigned>(pct) * 0x7FU + 50U) / 100U);
    // Applies the gain locally and sends an AVRCP volume-changed notification to the phone
    s_a2dp_sink.set_volume(avrc);
    taskENTER_CRITICAL(&s_media_mux);
    s_media.volume_pct = pct;
    taskEXIT_CRITICAL(&s_media_mux);
    notifyMediaChanged();
    return s_a2dp_sink.is_avrc_connected();
}

ActiveAudioSource AudioPipeline::activeSource() const {
    return static_cast<ActiveAudioSource>(s_active_source.load(std::memory_order_relaxed));
}

LedAudioMetrics AudioPipeline::audioMetrics() const {
    auto* d = s_dsp_ptr.load(std::memory_order_acquire);
    return d ? d->ledMetrics() : LedAudioMetrics{};
}

bool AudioPipeline::isA2dpConnected() const {
    return s_a2dp_sink.is_connected();
}

uint16_t AudioPipeline::currentSampleRate() const {
    return s_a2dp_sink.sample_rate();
}

} // namespace a2dp_dsp
