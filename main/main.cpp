#include "board_config.h"
#include "audio/audio_pipeline.h"
#include "control/ble_gatt.h"
#include "control/pot_controller.h"
#include "control/power_controller.h"
#include "control/serial_cli.h"
#include "led/dmx_controller.h"
#include "led/led_controller.h"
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
a2dp_dsp::LedController s_led;
a2dp_dsp::DmxController s_dmx;
a2dp_dsp::PowerController s_power;
bool s_last_mute = false;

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
    if (cfg.mute && !s_last_mute) {
        s_led.triggerStatusOverlay(0xEF, 0x44, 0x44, 1100);
    }
    s_last_mute = cfg.mute;
}

void applyLedConfigCallback(const a2dp_dsp::LedConfig& cfg, void* /*ctx*/) {
    s_led.setConfig(cfg);
}

void notifyBleLedCallback(void* ctx) {
    auto* ble = static_cast<a2dp_dsp::BleGattServer*>(ctx);
    if (ble) {
        ble->notifyLedChanged();
    }
}

void applyDmxConfigCallback(const a2dp_dsp::DmxConfig& cfg, void* ctx) {
    auto* dmx = static_cast<a2dp_dsp::DmxController*>(ctx);
    if (dmx) {
        dmx->setConfig(cfg);
        s_led.wake();
    }
}

void dmxFlashCallback(uint16_t ms, bool hold, bool stop, void* ctx) {
    auto* dmx = static_cast<a2dp_dsp::DmxController*>(ctx);
    if (dmx) {
        if (stop) dmx->stopFlash();
        else dmx->triggerFlash(ms, hold);
        s_led.wake();
    }
}

bool dmxChannelCallback(uint16_t ch, int val, void* ctx) {
    auto* dmx = static_cast<a2dp_dsp::DmxController*>(ctx);
    if (!dmx) return false;
    if (ch == 0U || val < 0) {
        dmx->clearChannelOverrides();
        s_led.wake();
        return true;
    }
    const bool ok = dmx->setChannelOverride(ch, static_cast<uint8_t>(val));
    if (ok) s_led.wake();
    return ok;
}

bool dmxFlashStateCallback(void* ctx) {
    auto* dmx = static_cast<a2dp_dsp::DmxController*>(ctx);
    return dmx ? dmx->isFlashActive() : false;
}

void notifyBleDmxCallback(void* ctx) {
    auto* ble = static_cast<a2dp_dsp::BleGattServer*>(ctx);
    if (ble) {
        ble->notifyDmxChanged();
    }
}

a2dp_dsp::LedRenderContext getLedRenderContextCallback(void* /*ctx*/) {
    a2dp_dsp::LedRenderContext c;
    c.audio = s_audio.audioMetrics();
    c.active_source = static_cast<uint8_t>(s_audio.activeSource());
    c.bt_connected = s_audio.isA2dpConnected();
    c.muted = s_params.codecConfig().mute;
    return c;
}

a2dp_dsp::LedAudioMetrics getMeterCallback(void* /*ctx*/) {
    return s_audio.audioMetrics();
}

void onSourceChangedCallback(void* ctx) {
    auto* ble = static_cast<a2dp_dsp::BleGattServer*>(ctx);
    if (ble) {
        ble->notifyStateChanged();
    }
    switch (s_audio.activeSource()) {
        case a2dp_dsp::ActiveAudioSource::Bluetooth: s_led.triggerStatusOverlay(0xE2, 0xB8, 0x57, 900); break;
        case a2dp_dsp::ActiveAudioSource::Aux:       s_led.triggerStatusOverlay(0x10, 0xB9, 0x81, 900); break;
        case a2dp_dsp::ActiveAudioSource::Mix:       s_led.triggerStatusOverlay(0xA8, 0x55, 0xF7, 900); break;
        default:                                     s_led.triggerStatusOverlay(0x38, 0xBD, 0xF8, 700); break;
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

void applySoundConfigCallback(bool enabled, uint8_t vol, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    if (audio) {
        audio->setSystemSoundsConfig(enabled, vol);
    }
}

bool playSoundCallback(a2dp_dsp::SystemSound snd, void* ctx) {
    auto* audio = static_cast<a2dp_dsp::AudioPipeline*>(ctx);
    return audio ? audio->playSystemSound(snd) : false;
}

void applyBatteryConfigCallback(const a2dp_dsp::BatteryConfig& cfg, void* /*ctx*/) {
    s_power.setBatteryConfig(cfg);
}

a2dp_dsp::BatteryState getBatteryStateCallback(void* /*ctx*/) {
    return s_power.batteryState();
}

void showBatteryLedCallback(int override_pct, void* /*ctx*/) {
    const a2dp_dsp::BatteryConfig cfg = s_params.batteryConfig();
    const uint8_t pct = (override_pct >= 0 && override_pct <= 100)
        ? static_cast<uint8_t>(override_pct)
        : s_power.batteryState().display_pct;
    s_led.triggerBatteryOverlay(pct, cfg.led_style, 2500);
}

void notifyBleBatCallback(void* ctx) {
    auto* ble = static_cast<a2dp_dsp::BleGattServer*>(ctx);
    if (ble) {
        ble->notifyBatteryChanged();
    }
}

void onBatteryChangedCallback(const a2dp_dsp::BatteryState& /*st*/, void* ctx) {
    auto* ble = static_cast<a2dp_dsp::BleGattServer*>(ctx);
    if (ble) {
        ble->notifyBatteryChanged();
    }
}

void powerShortPressCallback(void* /*ctx*/) {
    const a2dp_dsp::BatteryConfig cfg = s_params.batteryConfig();
    if (cfg.led_ind != 0U) {
        const a2dp_dsp::BatteryState st = s_power.batteryState();
        s_led.triggerBatteryOverlay(st.display_pct, cfg.led_style, 2500);
    }
}

void powerShutdownCallback(void* /*ctx*/) {
    s_led.triggerStatusOverlay(0xEF, 0x44, 0x44, 1500);
    s_audio.playSystemSound(a2dp_dsp::SystemSound::Shutdown, true); // blocks until chime ends
    auto cfg = s_params.codecConfig();
    cfg.mute = true;
    s_audio.setCodecConfig(cfg);
    s_params.saveToNvs();
}

bool powerCommandCallback(a2dp_dsp::ParameterManager::PowerAction act, std::string& reply, void* /*ctx*/) {
    switch (act) {
        case a2dp_dsp::ParameterManager::PowerAction::Status:
            reply = std::string("rev=") + std::to_string(BOARD_VOLTI_REV) +
                    " pwr_ctrl=" + (A2DP_DSP_ENABLE_POWER_CTRL ? "ON" : "OFF") +
                    " amp=" + (s_power.isAmpEnabled() ? "ON" : "OFF") +
                    " btn=" + (s_power.isButtonPressed() ? "PRESSED" : "RELEASED");
#if BOARD_VIN_OK_GPIO >= 0
            reply += s_power.isVinPresent() ? " vin=OK" : " vin=ABSENT";
#endif
#if BOARD_HAS_VBAT_ADC
            {
                const a2dp_dsp::BatteryState bst = s_power.batteryState();
                char vbuf[40];
                if (bst.valid && bst.display_pct <= 100U) {
                    std::snprintf(vbuf, sizeof(vbuf), " vbat=%.2fV (%u%%)",
                                  static_cast<double>(bst.vbat_mv) * 0.001,
                                  static_cast<unsigned>(bst.display_pct));
                } else {
                    std::snprintf(vbuf, sizeof(vbuf), " vbat=%.2fV",
                                  static_cast<double>(bst.vbat_mv) * 0.001);
                }
                reply += vbuf;
            }
#endif
            return true;
        case a2dp_dsp::ParameterManager::PowerAction::AmpOn:
            s_power.setAmpEnabled(true);
            if (!s_power.isAmpEnabled()) {
                reply = "ERR amp inhibited";
                return false;
            }
            reply = "OK amp = ON";
            return true;
        case a2dp_dsp::ParameterManager::PowerAction::AmpOff:
            s_power.setAmpEnabled(false);
            reply = "OK amp = OFF";
            return true;
        case a2dp_dsp::ParameterManager::PowerAction::Shutdown:
            reply = "OK shutting down...";
            s_power.requestShutdown();
            return true;
    }
    return false;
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
    // 0. Latch hardware soft-power hold & keep amplifier muted before anything else
    s_power.latchEarly();
    s_dmx.markEarly();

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
    s_audio.setSourceChangeNotifyCallback(onSourceChangedCallback, &s_ble);
    s_params.setMediaCallbacks(mediaCommandCallback, mediaInfoCallback, avrcVolumeCallback, &s_audio);
    s_audio.setMediaChangeNotifyCallback(notifyBleMediaCallback, &s_ble);
    s_params.setLedCallback(applyLedConfigCallback, nullptr);
    s_params.setLedNotifyCallback(notifyBleLedCallback, &s_ble);
    s_params.setDmxCallbacks(applyDmxConfigCallback, dmxFlashCallback, dmxChannelCallback, dmxFlashStateCallback, &s_dmx);
    s_params.setDmxNotifyCallback(notifyBleDmxCallback, &s_ble);
    s_ble.setMeterSource(getMeterCallback, nullptr);
    s_params.setPowerCallback(powerCommandCallback, nullptr);
    s_params.setBatteryCallbacks(applyBatteryConfigCallback, getBatteryStateCallback, showBatteryLedCallback, nullptr);
    s_params.setBatteryNotifyCallback(notifyBleBatCallback, &s_ble);
    s_power.setBatteryChangeCallback(onBatteryChangedCallback, &s_ble);
    s_params.setSoundCallbacks(applySoundConfigCallback, playSoundCallback, &s_audio);
    s_last_mute = s_params.codecConfig().mute;
    s_params.reapplyAll();

    if (!s_led.begin(s_params.ledConfig(), getLedRenderContextCallback, nullptr, &s_dmx)) {
        ESP_LOGW(TAG, "LedController disabled or failed to start");
    }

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
    if (!s_power.begin(powerShutdownCallback, nullptr, powerShortPressCallback, nullptr)) {
        ESP_LOGW(TAG, "PowerController failed to start");
    }
    s_audio.playSystemSound(a2dp_dsp::SystemSound::Startup);

    ESP_LOGI(TAG, "System ready ('%s'). Free heap: %lu bytes",
             dev_name.c_str(),
             static_cast<unsigned long>(esp_get_free_heap_size()));
}
