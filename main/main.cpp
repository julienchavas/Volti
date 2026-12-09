#include "board_config.h"
#include "audio/audio_pipeline.h"
#include "control/ble_gatt.h"
#include "control/pot_controller.h"
#include "control/serial_cli.h"
#include "params/dsp_params.h"

#include <string>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"

namespace {

const char* TAG = "APP_MAIN";

a2dp_dsp::AudioPipeline s_audio;
a2dp_dsp::ParameterManager s_params;
a2dp_dsp::BleGattServer s_ble(s_params);
a2dp_dsp::PotController s_pots(s_params);
a2dp_dsp::SerialCli s_cli(s_params);

void applyDspParamCallback(const char* label, float value, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    if (audio) {
        audio->setDspParam(label, value);
    }
}

void applyEqModeCallback(uint8_t mode, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    if (audio) {
        audio->setEqMode(mode);
    }
}

void applyCalEnableCallback(bool enabled, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    if (audio) {
        audio->setCalEnabled(enabled);
    }
}

void applyPeqBandCallback(bool is_cal, size_t idx, const a2dp_dsp::PeqBandConfig& cfg, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    if (audio) {
        audio->setPeqBand(is_cal, idx, cfg);
    }
}

void applyPeqResetCallback(bool is_cal, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    if (audio) {
        audio->resetPeqBank(is_cal);
    }
}

void applySourceModeCallback(a2dp_dsp::AudioSourceMode mode, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    if (audio) {
        audio->setSourceMode(mode);
    }
}

void applyCodecConfigCallback(const a2dp_dsp::CodecConfig& cfg, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    if (audio) {
        audio->setCodecConfig(cfg);
    }
}

void applyDeviceNameCallback(const char* name, void* /*ctx*/) {
    s_audio.setDeviceName(name);
    s_ble.setDeviceName(name);
}

a2dp_dsp::ActiveAudioSource getActiveSourceCallback(void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    return audio ? audio->activeSource() : a2dp_dsp::ActiveAudioSource::None;
}

bool playTestToneCallback(uint32_t freq_hz, uint32_t duration_ms, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    return audio ? audio->playTestTone(freq_hz, duration_ms) : false;
}

bool dumpCodecRegsCallback(std::string& out, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    return audio ? audio->dumpCodecRegs(out) : false;
}

void notifyBleStateCallback(void* ctx) {
    auto* ble = static_cast<a2dp_dsp::BleGattServer*>(ctx);
    if (ble) {
        ble->notifyStateChanged();
    }
}

void notifyBleMediaCallback(void* ctx) {
    auto* ble = static_cast<a2dp_dsp::BleGattServer*>(ctx);
    if (ble) {
        ble->notifyMediaChanged();
    }
}

bool mediaCommandCallback(a2dp_dsp::MediaCommand cmd, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    return audio ? audio->mediaCommand(cmd) : false;
}

bool avrcVolumeCallback(uint8_t pct, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    return audio ? audio->setAvrcVolumePct(pct) : false;
}

a2dp_dsp::MediaInfo mediaInfoCallback(void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    return audio ? audio->mediaInfo() : a2dp_dsp::MediaInfo{};
}

void initNvs() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition needs erase (%s), erasing...", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

} // namespace

extern "C" void app_main(void) {
    // 1. Initialize NVS and load saved configuration (including Bluetooth mode & device name)
    initNvs();
    s_params.begin(A2DP_DSP_POTS_DEFAULT_ACTIVE != 0);
    const std::string dev_name = s_params.deviceName();
    const bool dual_mode = s_params.isBtDualMode();

    ESP_LOGI(TAG, "=== %s Booting (%s) ===", dev_name.c_str(),
             dual_mode ? "Dual-Mode" : "Classic-Only");

    // 2. Initialize Bluetooth Controller & Bluedroid
    if (!s_audio.initBluetooth(dual_mode)) {
        ESP_LOGE(TAG, "Bluetooth init failed!");
        return;
    }

    // 3. Start I2S + ES8388 (if enabled) + FaustStream<DynamicBassDSP> + A2DP + AUX task
    if (!s_audio.begin(dev_name.c_str(), dual_mode)) {
        ESP_LOGE(TAG, "AudioPipeline startup failed!");
        return;
    }

    // 4. Connect ParameterManager callbacks and apply saved DSP/Codec/Source state
    s_params.setApplyCallback(applyDspParamCallback, &s_audio);
    s_params.setEqModeCallback(applyEqModeCallback, &s_audio);
    s_params.setCalEnableCallback(applyCalEnableCallback, &s_audio);
    s_params.setPeqBandCallback(applyPeqBandCallback, &s_audio);
    s_params.setPeqResetCallback(applyPeqResetCallback, &s_audio);
    s_params.setSourceCallback(applySourceModeCallback, &s_audio);
    s_params.setCodecCallback(applyCodecConfigCallback, &s_audio);
    s_params.setNameCallback(applyDeviceNameCallback, nullptr);
    s_params.setActiveSourceGetter(getActiveSourceCallback, &s_audio);
    s_params.setToneCallback(playTestToneCallback, &s_audio);
    s_params.setRegsCallback(dumpCodecRegsCallback, &s_audio);
    s_params.setNotifyCallback(notifyBleStateCallback, &s_ble);
    s_audio.setSourceChangeNotifyCallback(notifyBleStateCallback, &s_ble);
    s_params.setMediaCallbacks(mediaCommandCallback, mediaInfoCallback, avrcVolumeCallback, &s_audio);
    s_audio.setMediaChangeNotifyCallback(notifyBleMediaCallback, &s_ble);
    s_params.reapplyAll();

    // 5. Start Control Interfaces (BLE GATT if dual_mode, ADC Pots + Source Btn, Serial CLI)
    if (dual_mode) {
        if (!s_ble.begin(dev_name.c_str())) {
            ESP_LOGW(TAG, "BLE GATT server failed to start");
        }
    } else {
        ESP_LOGI(TAG, "BLE GATT skipped (Bluetooth Classic-only mode)");
    }
    if (!s_pots.begin()) {
        ESP_LOGW(TAG, "PotController failed to start");
    }
    if (!s_params.startAutosave(A2DP_DSP_AUTOSAVE_DELAY_MS)) {
        ESP_LOGW(TAG, "Autosave task failed to start");
    }
    if (!s_cli.begin()) {
        ESP_LOGW(TAG, "SerialCli failed to start");
    }

    ESP_LOGI(TAG, "System ready ('%s'). Free heap: %lu bytes",
             dev_name.c_str(),
             static_cast<unsigned long>(esp_get_free_heap_size()));
}
