#include "params/dsp_params.h"
#include "board_config.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include "nvs.h"

namespace a2dp_dsp {

namespace {

const char* TAG = "DSP_PARAMS";
const char* kNvsNamespace = "dsp_cfg";
const char* kNvsFactoryNamespace = "factory"; // serial number: never touched by save/reset
const char* kNvsKey = "state_v6"; // key kept across versions: v6 blobs are migrated on load
constexpr uint32_t kNvsMagic = 0x44535036U; // "DSP6"
constexpr uint16_t kNvsVersion = 7U;

const char* kNvsPeqKey = "peq_v1";
constexpr uint32_t kNvsPeqMagic = 0x50455131U; // "PEQ1"
constexpr uint16_t kNvsPeqVersion = 1U;

const char* kNvsLedKey = "led_v1";
constexpr uint32_t kNvsLedMagic = 0x4C454431U; // "LED1"
constexpr uint16_t kNvsLedVersion = 1U;

const char* kNvsDmxKey = "dmx_v1";
constexpr uint32_t kNvsDmxMagic = 0x444D5831U; // "DMX1"
constexpr uint16_t kNvsDmxVersion = 1U;

struct NvsBlob {
    uint32_t magic;
    uint16_t version;
    uint8_t pots_enabled;
    uint8_t bt_dual_mode;
    uint8_t source_mode;
    CodecConfig codec;
    char device_name[kMaxDeviceNameLen + 1];
    float values[kParamCount];
};

struct NvsPeqBlob {
    uint32_t magic;
    uint16_t version;
    uint8_t eq_mode;
    uint8_t cal_enabled;
    PeqBandConfig cal_bands[kPeqBandCount];
    PeqBandConfig user_peq_bands[kPeqBandCount];
};

struct NvsLedBlob {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    LedConfig cfg;
};

struct NvsDmxBlob {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    DmxConfig cfg;
};

const char* kNvsSoundKey = "snd_v1";
constexpr uint32_t kNvsSoundMagic = 0x534E4431U; // "SND1"
constexpr uint16_t kNvsSoundVersion = 1U;

struct NvsSoundBlob {
    uint32_t magic;
    uint16_t version;
    uint8_t enabled;
    uint8_t volume;
};

const char* kNvsBatKey = "bat_v1";
constexpr uint32_t kNvsBatMagic = 0x42415431U; // "BAT1"
constexpr uint16_t kNvsBatVersion = 1U;

struct NvsBatBlob {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    BatteryConfig cfg;
};

void rebootTimerCb(void* /*arg*/) {
    esp_restart();
}

void scheduleRestartMs(uint64_t delay_ms) {
    esp_timer_create_args_t args = {};
    args.callback = rebootTimerCb;
    args.name = "volti_reboot";
    esp_timer_handle_t h = nullptr;
    if (esp_timer_create(&args, &h) == ESP_OK && h != nullptr) {
        esp_timer_start_once(h, delay_ms * 1000ULL);
    } else {
        esp_restart();
    }
}

const ParamDesc kDescriptors[kParamCount] = {
    {ParamId::Bypass,      "bypass",       0.0f,    1.0f,    0.0f,  1.0f,  ""},
    {ParamId::SubFreq,     "sub_freq",    25.0f,   90.0f,   48.0f,  1.0f,  "Hz"},
    {ParamId::BassFreq,    "bass_freq",   60.0f,  160.0f,   95.0f,  1.0f,  "Hz"},
    {ParamId::BassGain,    "bass_gain",    0.0f,   12.0f,    6.0f,  0.1f,  "dB"},
    {ParamId::HarmDrive,   "harm_drive",   0.5f,    6.0f,    2.5f,  0.1f,  "x"},
    {ParamId::HarmMix,     "harm_mix",     0.0f,    1.0f,    0.35f, 0.01f, ""},
    {ParamId::HarmLo,      "harm_lo",     70.0f,  160.0f,  100.0f,  1.0f,  "Hz"},
    {ParamId::HarmHi,      "harm_hi",    160.0f,  400.0f,  240.0f,  5.0f,  "Hz"},
    {ParamId::DynThresh,   "dyn_thresh", -40.0f,   -3.0f,  -18.0f,  0.5f,  "dBFS"},
    {ParamId::DynRatio,    "dyn_ratio",    0.0f,    1.0f,    0.75f, 0.05f, ""},
    {ParamId::AttMs,       "att_ms",       1.0f,   50.0f,    6.0f,  0.5f,  "ms"},
    {ParamId::RelMs,       "rel_ms",      30.0f,  500.0f,  140.0f,  5.0f,  "ms"},
    {ParamId::OutGain,     "out_gain",   -24.0f,    6.0f,   -1.5f,  0.5f,  "dB"},
    {ParamId::EqBass,      "eq_bass",    -12.0f,   12.0f,    0.0f,  0.5f,  "dB"},
    {ParamId::EqMid,       "eq_mid",     -12.0f,   12.0f,    0.0f,  0.5f,  "dB"},
    {ParamId::EqTreble,    "eq_treble",  -12.0f,   12.0f,    0.0f,  0.5f,  "dB"},
    {ParamId::Comfort,     "comfort",      0.0f,    1.0f,    0.0f,  1.0f,  ""},
    {ParamId::ComfortDb,   "comfort_db",   0.0f,    9.0f,    4.0f,  0.5f,  "dB"},
    {ParamId::ComfortFreq, "comfort_freq",2500.0f,5000.0f,3500.0f, 50.0f,  "Hz"},
    {ParamId::MasterVol,   "master_vol",   0.0f,  100.0f,   80.0f,  1.0f,  "%"},
    {ParamId::BtMix,       "bt_mix",       0.0f,  100.0f,  100.0f,  1.0f,  "%"},
    {ParamId::AuxMix,      "aux_mix",      0.0f,  200.0f,  100.0f,  1.0f,  "%"},
    {ParamId::MicHpf,      "mic_hpf",      0.0f,    1.0f,    1.0f,  1.0f,  ""},
    {ParamId::EchoMix,     "echo_mix",     0.0f,  100.0f,    0.0f,  1.0f,  "%"},
    {ParamId::EchoMs,      "echo_ms",     60.0f,  250.0f,  160.0f,  5.0f,  "ms"},
    {ParamId::Loudness,    "loudness",     0.0f,    1.0f,    0.0f,  1.0f,  ""},
    {ParamId::Night,       "night",        0.0f,    1.0f,    0.0f,  1.0f,  ""},
    {ParamId::Voice,       "voice",        0.0f,    1.0f,    0.0f,  1.0f,  ""},
    {ParamId::Width,       "width",        0.0f,  200.0f,  100.0f,  1.0f,  "%"},
    {ParamId::Xover,       "xover",        0.0f,    1.0f,    0.0f,  1.0f,  ""},
    {ParamId::XoFreq,      "xo_freq",     40.0f, 4000.0f, 2000.0f,  1.0f,  "Hz"},
    {ParamId::XoDelay,     "xo_delay",   -10.0f,   10.0f,    0.0f,  0.1f,  "ms"},
};

struct PresetEntry {
    const char* name;
    float values[kCoreParamCount];
};

// Order matches ParamId enum (the 25 core parameters; presets never touch the listening FX):
const PresetEntry kPresets[] = {
    {"flat",      {0.0f, 30.0f,  85.0f, 0.0f, 1.0f, 0.00f,  90.0f, 220.0f, -18.0f, 0.00f, 6.0f, 140.0f,  0.0f,  0.0f,  0.0f,  0.0f, 0.0f, 4.0f, 3500.0f, 80.0f, 100.0f, 100.0f, 1.0f,  0.0f, 160.0f}},
    {"small_spk", {0.0f, 58.0f, 105.0f, 5.5f, 3.2f, 0.50f, 110.0f, 260.0f, -20.0f, 0.85f, 5.0f, 130.0f, -2.0f,  2.0f,  0.5f,  1.0f, 0.0f, 4.0f, 3500.0f, 80.0f, 100.0f, 100.0f, 1.0f,  0.0f, 160.0f}},
    {"bookshelf", {0.0f, 45.0f,  95.0f, 6.5f, 2.4f, 0.32f,  95.0f, 230.0f, -17.0f, 0.70f, 6.0f, 150.0f, -1.5f,  1.0f,  0.0f,  0.0f, 0.0f, 4.0f, 3500.0f, 80.0f, 100.0f, 100.0f, 1.0f,  0.0f, 160.0f}},
    {"deep_club", {0.0f, 36.0f, 100.0f, 9.5f, 3.0f, 0.40f,  90.0f, 240.0f, -15.0f, 0.80f, 4.0f, 160.0f, -3.0f,  3.5f, -1.0f,  1.5f, 0.0f, 4.0f, 3500.0f, 80.0f, 100.0f, 100.0f, 1.0f,  0.0f, 160.0f}},
    {"relax",     {0.0f, 42.0f,  90.0f, 4.5f, 2.0f, 0.25f,  95.0f, 220.0f, -20.0f, 0.75f, 8.0f, 160.0f, -1.5f,  2.0f, -0.5f, -1.5f, 1.0f, 5.0f, 3500.0f, 80.0f, 100.0f, 100.0f, 1.0f,  0.0f, 160.0f}},
    {"karaoke",   {0.0f, 45.0f,  95.0f, 5.0f, 2.2f, 0.30f,  95.0f, 230.0f, -17.0f, 0.70f, 6.0f, 150.0f, -1.5f,  0.5f, -1.0f,  0.0f, 0.0f, 4.0f, 3500.0f, 80.0f,  75.0f, 120.0f, 1.0f, 28.0f, 165.0f}},
};

bool equalsIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + 32) : *b;
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

bool parseBoolToken(const char* tok, bool& out) {
    if (!tok) return false;
    if (equalsIgnoreCase(tok, "1") || equalsIgnoreCase(tok, "on") || equalsIgnoreCase(tok, "true")) {
        out = true;
        return true;
    }
    if (equalsIgnoreCase(tok, "0") || equalsIgnoreCase(tok, "off") || equalsIgnoreCase(tok, "false")) {
        out = false;
        return true;
    }
    return false;
}

// Escapes '"' and '\\' (control characters are already stripped by AudioPipeline).
// Worst case doubles the length: 2 * (96 + 64 + 48) + 75 B of keys/numbers = 491 B <= 509 B (MTU 512).
void appendJsonEscaped(std::string& out, const char* s) {
    for (const char* p = s; p && *p; ++p) {
        if (*p == '"' || *p == '\\') out += '\\';
        out += *p;
    }
}

const char* mediaStatusToStr(MediaPlayStatus st) {
    switch (st) {
        case MediaPlayStatus::Stopped: return "stopped";
        case MediaPlayStatus::Playing: return "playing";
        case MediaPlayStatus::Paused:  return "paused";
        case MediaPlayStatus::FwdSeek: return "ffwd";
        case MediaPlayStatus::RevSeek: return "rewind";
        default:                       return "unknown";
    }
}

const char* backendCodecTag() {
#if BOARD_CODEC_TYPE == BOARD_CODEC_ES8388
    return "es8388";
#elif BOARD_PCM_ENABLE_ADC != 0
    return "pcm_rxtx";
#else
    return "pcm_tx";
#endif
}

} // namespace

ParameterManager::ParameterManager() {
    mutex_ = xSemaphoreCreateMutex();
    for (size_t i = 0; i < kParamCount; ++i) {
        values_[i] = kDescriptors[i].default_val;
    }
    codec_cfg_ = defaultCodecConfig();
    std::strncpy(device_name_, A2DP_DSP_DEVICE_NAME, kMaxDeviceNameLen);
    device_name_[kMaxDeviceNameLen] = '\0';
    defaultPeqBands(cal_bands_);
    defaultPeqBands(user_peq_bands_);
    led_cfg_ = defaultLedConfig(BOARD_LED_DEFAULT_COUNT, BOARD_LED_DEFAULT_BRIGHTNESS);
    dmx_cfg_ = defaultDmxConfig(BOARD_DMX_DEFAULT_BRIGHTNESS);
    bat_cfg_ = defaultBatteryConfig(BOARD_HAS_VBAT_ADC != 0, BOARD_VBAT_R_TOP_DEFAULT_KOHM);
}

ParameterManager::~ParameterManager() {
    if (mutex_) {
        vSemaphoreDelete(mutex_);
        mutex_ = nullptr;
    }
}

void ParameterManager::setApplyCallback(ApplyFn fn, void* ctx) {
    apply_fn_ = fn;
    apply_ctx_ = ctx;
}

void ParameterManager::setNotifyCallback(NotifyFn fn, void* ctx) {
    notify_fn_ = fn;
    notify_ctx_ = ctx;
}

void ParameterManager::setSourceCallback(SourceFn fn, void* ctx) {
    source_fn_ = fn;
    source_ctx_ = ctx;
}

void ParameterManager::setCodecCallback(CodecFn fn, void* ctx) {
    codec_fn_ = fn;
    codec_ctx_ = ctx;
}

void ParameterManager::setNameCallback(NameFn fn, void* ctx) {
    name_fn_ = fn;
    name_ctx_ = ctx;
}

void ParameterManager::setActiveSourceGetter(ActiveSourceFn fn, void* ctx) {
    active_src_fn_ = fn;
    active_src_ctx_ = ctx;
}

void ParameterManager::setToneCallback(ToneFn fn, void* ctx) {
    tone_fn_ = fn;
    tone_ctx_ = ctx;
}

void ParameterManager::setRegsCallback(RegsFn fn, void* ctx) {
    regs_fn_ = fn;
    regs_ctx_ = ctx;
}

void ParameterManager::setPowerCallback(PowerFn fn, void* ctx) {
    power_fn_ = fn;
    power_ctx_ = ctx;
}

void ParameterManager::setSoundCallbacks(SoundCfgFn cfg_fn, SoundPlayFn play_fn, void* ctx) {
    sound_cfg_fn_ = cfg_fn;
    sound_play_fn_ = play_fn;
    sound_ctx_ = ctx;
}

bool ParameterManager::isSystemSoundsEnabled() const {
    bool en = false;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        en = sound_enabled_;
        xSemaphoreGive(mutex_);
    }
    return en;
}

uint8_t ParameterManager::systemSoundsVolume() const {
    uint8_t v = 0;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        v = sound_volume_;
        xSemaphoreGive(mutex_);
    }
    return v;
}

void ParameterManager::setSystemSoundsConfig(bool enabled, uint8_t volume_pct) {
    if (volume_pct > 100U) volume_pct = 100U;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        sound_enabled_ = enabled;
        sound_volume_ = volume_pct;
        xSemaphoreGive(mutex_);
    }
    if (sound_cfg_fn_) sound_cfg_fn_(enabled, volume_pct, sound_ctx_);
    markDirty();
}

void ParameterManager::setMediaCallbacks(MediaCmdFn cmd_fn, MediaInfoFn info_fn, AvrcVolumeFn vol_fn, void* ctx) {
    media_cmd_fn_ = cmd_fn;
    media_info_fn_ = info_fn;
    avrc_volume_fn_ = vol_fn;
    media_ctx_ = ctx;
}

void ParameterManager::setEqModeCallback(EqModeFn fn, void* ctx) {
    eq_mode_fn_ = fn;
    eq_mode_ctx_ = ctx;
}

void ParameterManager::setCalEnableCallback(CalEnableFn fn, void* ctx) {
    cal_enable_fn_ = fn;
    cal_enable_ctx_ = ctx;
}

void ParameterManager::setPeqBandCallback(PeqBandFn fn, void* ctx) {
    peq_band_fn_ = fn;
    peq_band_ctx_ = ctx;
}

void ParameterManager::setPeqResetCallback(PeqResetFn fn, void* ctx) {
    peq_reset_fn_ = fn;
    peq_reset_ctx_ = ctx;
}

void ParameterManager::setLedCallback(LedFn fn, void* ctx) {
    led_fn_ = fn;
    led_ctx_ = ctx;
}

void ParameterManager::setLedNotifyCallback(NotifyFn fn, void* ctx) {
    led_notify_fn_ = fn;
    led_notify_ctx_ = ctx;
}

void ParameterManager::setDmxCallbacks(DmxFn cfg_fn, DmxFlashFn flash_fn, DmxChanFn chan_fn,
                                       DmxFlashStateFn flash_state_fn, void* ctx) {
    dmx_fn_ = cfg_fn;
    dmx_flash_fn_ = flash_fn;
    dmx_chan_fn_ = chan_fn;
    dmx_flash_state_fn_ = flash_state_fn;
    dmx_ctx_ = ctx;
}

void ParameterManager::setDmxNotifyCallback(NotifyFn fn, void* ctx) {
    dmx_notify_fn_ = fn;
    dmx_notify_ctx_ = ctx;
}

void ParameterManager::setBatteryCallbacks(BatCfgFn cfg_fn, BatStateFn state_fn, BatShowFn show_fn, void* ctx) {
    bat_cfg_fn_ = cfg_fn;
    bat_state_fn_ = state_fn;
    bat_show_fn_ = show_fn;
    bat_ctx_ = ctx;
}

void ParameterManager::setBatteryNotifyCallback(NotifyFn fn, void* ctx) {
    bat_notify_fn_ = fn;
    bat_notify_ctx_ = ctx;
}

bool ParameterManager::begin(bool default_pots_enabled) {
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        for (size_t i = 0; i < kParamCount; ++i) {
            values_[i] = kDescriptors[i].default_val;
        }
        pots_enabled_ = default_pots_enabled;
        bt_dual_mode_ = true;
#if BOARD_HAS_ANALOG_INPUT
        source_mode_ = AudioSourceMode::Auto;
#else
        source_mode_ = AudioSourceMode::Bluetooth;
#endif
        codec_cfg_ = defaultCodecConfig();
        std::strncpy(device_name_, A2DP_DSP_DEVICE_NAME, kMaxDeviceNameLen);
        device_name_[kMaxDeviceNameLen] = '\0';
        eq_mode_ = 0;
        cal_enabled_ = false;
        defaultPeqBands(cal_bands_);
        defaultPeqBands(user_peq_bands_);
        led_cfg_ = defaultLedConfig(BOARD_LED_DEFAULT_COUNT, BOARD_LED_DEFAULT_BRIGHTNESS);
        last_active_led_mode_ = LedMode::Status;
        dmx_cfg_ = defaultDmxConfig(BOARD_DMX_DEFAULT_BRIGHTNESS);
        bat_cfg_ = defaultBatteryConfig(BOARD_HAS_VBAT_ADC != 0, BOARD_VBAT_R_TOP_DEFAULT_KOHM);
        sound_enabled_ = (A2DP_DSP_ENABLE_SYSTEM_SOUNDS != 0);
        sound_volume_ = BOARD_SYSTEM_SOUND_DEFAULT_VOL;
        xSemaphoreGive(mutex_);
    }

    const bool loaded = loadFromNvs();
    if (!loaded) {
        ESP_LOGI(TAG, "No saved NVS config found; using defaults ('%s').", device_name_);
        reapplyAll();
    }
    return loaded;
}

void ParameterManager::reapplyAll() {
    float snapshot[kParamCount];
    AudioSourceMode src_snap = AudioSourceMode::Auto;
    CodecConfig codec_snap = {};
    char name_snap[kMaxDeviceNameLen + 1] = {};
    uint8_t eq_mode_snap = 0;
    bool cal_en_snap = false;
    PeqBandConfig cal_snap[kPeqBandCount] = {};
    PeqBandConfig peq_snap[kPeqBandCount] = {};
    LedConfig led_snap = {};
    DmxConfig dmx_snap = {};
    BatteryConfig bat_snap = {};
    bool snd_en_snap = true;
    uint8_t snd_vol_snap = BOARD_SYSTEM_SOUND_DEFAULT_VOL;

    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        std::memcpy(snapshot, values_, sizeof(snapshot));
        src_snap = source_mode_;
        codec_snap = codec_cfg_;
        std::memcpy(name_snap, device_name_, sizeof(name_snap));
        eq_mode_snap = eq_mode_;
        cal_en_snap = cal_enabled_;
        std::memcpy(cal_snap, cal_bands_, sizeof(cal_snap));
        std::memcpy(peq_snap, user_peq_bands_, sizeof(peq_snap));
        led_snap = led_cfg_;
        dmx_snap = dmx_cfg_;
        bat_snap = bat_cfg_;
        snd_en_snap = sound_enabled_;
        snd_vol_snap = sound_volume_;
        xSemaphoreGive(mutex_);
    } else {
        return;
    }

    for (size_t i = 0; i < kParamCount; ++i) {
        pushToDsp(kDescriptors[i].name, snapshot[i]);
    }
    if (sound_cfg_fn_) sound_cfg_fn_(snd_en_snap, snd_vol_snap, sound_ctx_);
    pushSourceMode(src_snap);
    pushCodecConfig(codec_snap);
    pushDeviceName(name_snap);
    pushLedConfig(led_snap);
    pushDmxConfig(dmx_snap);
    pushBatteryConfig(bat_snap);
    if (eq_mode_fn_) eq_mode_fn_(eq_mode_snap, eq_mode_ctx_);
    if (cal_enable_fn_) cal_enable_fn_(cal_en_snap, cal_enable_ctx_);
    if (peq_band_fn_) {
        for (size_t i = 0; i < kPeqBandCount; ++i) {
            peq_band_fn_(true, i, cal_snap[i], peq_band_ctx_);
            peq_band_fn_(false, i, peq_snap[i], peq_band_ctx_);
        }
    }
}

bool ParameterManager::set(ParamId id, float value, bool notify) {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= kParamCount) return false;

    const ParamDesc& desc = kDescriptors[idx];
    const float clamped = clampAndSnap(desc, value);

    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        values_[idx] = clamped;
        xSemaphoreGive(mutex_);
    }

    pushToDsp(desc.name, clamped);
    markDirty();
    if (notify) {
        triggerNotify();
    }
    return true;
}

bool ParameterManager::setByName(const char* name, float value, bool notify) {
    const ParamDesc* desc = findByName(name);
    if (!desc) return false;
    return set(desc->id, value, notify);
}

float ParameterManager::get(ParamId id) const {
    const size_t idx = static_cast<size_t>(id);
    if (idx >= kParamCount) return 0.0f;
    float v = kDescriptors[idx].default_val;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        v = values_[idx];
        xSemaphoreGive(mutex_);
    }
    return v;
}

bool ParameterManager::getByName(const char* name, float& out_val) const {
    const ParamDesc* desc = findByName(name);
    if (!desc) return false;
    out_val = get(desc->id);
    return true;
}

bool ParameterManager::isPotsEnabled() const {
    bool en = false;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        en = pots_enabled_;
        xSemaphoreGive(mutex_);
    }
    return en;
}

void ParameterManager::setPotsEnabled(bool enabled, bool notify) {
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        pots_enabled_ = enabled;
        xSemaphoreGive(mutex_);
    }
    markDirty();
    if (notify) {
        triggerNotify();
    }
}

bool ParameterManager::isBtDualMode() const {
    bool dual = true;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        dual = bt_dual_mode_;
        xSemaphoreGive(mutex_);
    }
    return dual;
}

void ParameterManager::setBtDualMode(bool dual) {
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        bt_dual_mode_ = dual;
        xSemaphoreGive(mutex_);
    }
}

AudioSourceMode ParameterManager::sourceMode() const {
    AudioSourceMode m = AudioSourceMode::Auto;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        m = source_mode_;
        xSemaphoreGive(mutex_);
    }
    return m;
}

bool ParameterManager::setSourceMode(AudioSourceMode mode, bool notify) {
#if !BOARD_HAS_ANALOG_INPUT
    if (mode != AudioSourceMode::Bluetooth) {
        ESP_LOGW(TAG, "Analog input disabled in board_config.h; forcing BT mode");
        mode = AudioSourceMode::Bluetooth;
    }
#endif
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        source_mode_ = mode;
        xSemaphoreGive(mutex_);
    }
    pushSourceMode(mode);
    markDirty();
    if (notify) {
        triggerNotify();
    }
    return true;
}

AudioSourceMode ParameterManager::cycleSourceMode(bool notify) {
    AudioSourceMode next = AudioSourceMode::Auto;
#if BOARD_HAS_ANALOG_INPUT
    const AudioSourceMode cur = sourceMode();
    if (cur == AudioSourceMode::Auto) {
        next = AudioSourceMode::Bluetooth;
    } else if (cur == AudioSourceMode::Bluetooth) {
        next = AudioSourceMode::Aux;
    } else if (cur == AudioSourceMode::Aux) {
        next = AudioSourceMode::Mix;
    } else {
        next = AudioSourceMode::Auto;
    }
#else
    next = AudioSourceMode::Bluetooth;
#endif
    setSourceMode(next, notify);
    return next;
}

CodecConfig ParameterManager::codecConfig() const {
    CodecConfig c = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        c = codec_cfg_;
        xSemaphoreGive(mutex_);
    }
    return c;
}

bool ParameterManager::setCodecConfig(const CodecConfig& cfg, bool notify) {
    const CodecConfig clean = sanitizeCodecConfig(cfg);
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        codec_cfg_ = clean;
        xSemaphoreGive(mutex_);
    }
    pushCodecConfig(clean);
    markDirty();
    if (notify) {
        triggerNotify();
    }
    return true;
}

std::string ParameterManager::deviceName() const {
    std::string out;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        out = device_name_;
        xSemaphoreGive(mutex_);
    }
    return out;
}

bool ParameterManager::setDeviceName(const char* name, bool notify) {
    const std::string clean = sanitizeDeviceName(name);
    if (clean.empty()) return false;

    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        std::strncpy(device_name_, clean.c_str(), kMaxDeviceNameLen);
        device_name_[kMaxDeviceNameLen] = '\0';
        xSemaphoreGive(mutex_);
    }
    pushDeviceName(clean.c_str());
    markDirty();
    if (notify) {
        triggerNotify();
    }
    return true;
}

bool ParameterManager::applyPreset(const char* preset_name, bool notify) {
    if (!preset_name) return false;
    for (const auto& preset : kPresets) {
        if (equalsIgnoreCase(preset.name, preset_name)) {
            const bool is_karaoke = equalsIgnoreCase(preset_name, "karaoke");
            float cur_vol = 80.0f;
            float cur_bt_mix = 100.0f;
            float cur_aux_mix = 100.0f;
            float cur_mic_hpf = 1.0f;
            float cur_echo_mix = 0.0f;
            float cur_echo_ms = 160.0f;
            if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
                cur_vol      = values_[static_cast<size_t>(ParamId::MasterVol)];
                cur_bt_mix   = values_[static_cast<size_t>(ParamId::BtMix)];
                cur_aux_mix  = values_[static_cast<size_t>(ParamId::AuxMix)];
                cur_mic_hpf  = values_[static_cast<size_t>(ParamId::MicHpf)];
                cur_echo_mix = values_[static_cast<size_t>(ParamId::EchoMix)];
                cur_echo_ms  = values_[static_cast<size_t>(ParamId::EchoMs)];
                for (size_t i = 0; i < kCoreParamCount; ++i) {
                    values_[i] = clampAndSnap(kDescriptors[i], preset.values[i]);
                }
                values_[static_cast<size_t>(ParamId::MasterVol)] = cur_vol;
                if (!is_karaoke) {
                    values_[static_cast<size_t>(ParamId::BtMix)]   = cur_bt_mix;
                    values_[static_cast<size_t>(ParamId::AuxMix)]  = cur_aux_mix;
                    values_[static_cast<size_t>(ParamId::MicHpf)]  = cur_mic_hpf;
                    values_[static_cast<size_t>(ParamId::EchoMix)] = cur_echo_mix;
                    values_[static_cast<size_t>(ParamId::EchoMs)]  = cur_echo_ms;
                }
                xSemaphoreGive(mutex_);
            }
            reapplyAll();
            markDirty();
            if (notify) {
                triggerNotify();
            }
            return true;
        }
    }
    return false;
}

void ParameterManager::resetDefaults(bool notify) {
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        for (size_t i = 0; i < kParamCount; ++i) {
            // The crossover describes the wiring: resetting it would send full range to a tweeter
            const auto id = static_cast<ParamId>(i);
            if (id == ParamId::Xover || id == ParamId::XoFreq || id == ParamId::XoDelay) continue;
            values_[i] = kDescriptors[i].default_val;
        }
#if BOARD_HAS_ANALOG_INPUT
        source_mode_ = AudioSourceMode::Auto;
#else
        source_mode_ = AudioSourceMode::Bluetooth;
#endif
        codec_cfg_ = defaultCodecConfig();
        std::strncpy(device_name_, A2DP_DSP_DEVICE_NAME, kMaxDeviceNameLen);
        device_name_[kMaxDeviceNameLen] = '\0';
        eq_mode_ = 0;
        cal_enabled_ = false;
        defaultPeqBands(cal_bands_);
        defaultPeqBands(user_peq_bands_);
        led_cfg_ = defaultLedConfig(BOARD_LED_DEFAULT_COUNT, BOARD_LED_DEFAULT_BRIGHTNESS);
        last_active_led_mode_ = LedMode::Status;
        dmx_cfg_ = defaultDmxConfig(BOARD_DMX_DEFAULT_BRIGHTNESS);
        sound_enabled_ = (A2DP_DSP_ENABLE_SYSTEM_SOUNDS != 0);
        sound_volume_ = BOARD_SYSTEM_SOUND_DEFAULT_VOL;
        xSemaphoreGive(mutex_);
    }
    reapplyAll();
    markDirty();
    if (notify) {
        triggerNotify();
        triggerLedNotify();
        triggerDmxNotify();
    }
}

bool ParameterManager::saveToNvs() {
    // Changes made after this point stay dirty and trigger another autosave
    const int64_t dirty_at_snapshot = dirty_since_us_.load();
    NvsBlob blob = {};
    blob.magic = kNvsMagic;
    blob.version = kNvsVersion;

    NvsPeqBlob peq_blob = {};
    peq_blob.magic = kNvsPeqMagic;
    peq_blob.version = kNvsPeqVersion;

    NvsLedBlob led_blob = {};
    led_blob.magic = kNvsLedMagic;
    led_blob.version = kNvsLedVersion;

    NvsDmxBlob dmx_blob = {};
    dmx_blob.magic = kNvsDmxMagic;
    dmx_blob.version = kNvsDmxVersion;

    NvsSoundBlob snd_blob = {};
    snd_blob.magic = kNvsSoundMagic;
    snd_blob.version = kNvsSoundVersion;

    NvsBatBlob bat_blob = {};
    bat_blob.magic = kNvsBatMagic;
    bat_blob.version = kNvsBatVersion;

    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        blob.pots_enabled = pots_enabled_ ? 1U : 0U;
        blob.bt_dual_mode = bt_dual_mode_ ? 1U : 0U;
        blob.source_mode = static_cast<uint8_t>(source_mode_);
        blob.codec = codec_cfg_;
        std::memcpy(blob.device_name, device_name_, sizeof(blob.device_name));
        std::memcpy(blob.values, values_, sizeof(blob.values));
        peq_blob.eq_mode = eq_mode_;
        peq_blob.cal_enabled = cal_enabled_ ? 1U : 0U;
        std::memcpy(peq_blob.cal_bands, cal_bands_, sizeof(peq_blob.cal_bands));
        std::memcpy(peq_blob.user_peq_bands, user_peq_bands_, sizeof(peq_blob.user_peq_bands));
        led_blob.cfg = led_cfg_;
        dmx_blob.cfg = dmx_cfg_;
        bat_blob.cfg = bat_cfg_;
        snd_blob.enabled = sound_enabled_ ? 1U : 0U;
        snd_blob.volume = sound_volume_;
        xSemaphoreGive(mutex_);
    }

    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNvsNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open write failed: %s", esp_err_to_name(err));
        return false;
    }

    err = nvs_set_blob(handle, kNvsKey, &blob, sizeof(blob));
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, kNvsPeqKey, &peq_blob, sizeof(peq_blob));
    }
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, kNvsLedKey, &led_blob, sizeof(led_blob));
    }
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, kNvsDmxKey, &dmx_blob, sizeof(dmx_blob));
    }
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, kNvsSoundKey, &snd_blob, sizeof(snd_blob));
    }
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, kNvsBatKey, &bat_blob, sizeof(bat_blob));
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs save failed: %s", esp_err_to_name(err));
        return false;
    }
    int64_t expected = dirty_at_snapshot;
    dirty_since_us_.compare_exchange_strong(expected, 0);
    ESP_LOGI(TAG, "Saved DSP, codec & device name to NVS");
    return true;
}

bool ParameterManager::loadFromNvs() {
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNvsNamespace, NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return false;
    }

    NvsBlob blob = {};
    size_t sz = sizeof(blob);
    err = nvs_get_blob(handle, kNvsKey, &blob, &sz);

    NvsPeqBlob peq_blob = {};
    size_t peq_sz = sizeof(peq_blob);
    const esp_err_t peq_err = nvs_get_blob(handle, kNvsPeqKey, &peq_blob, &peq_sz);

    NvsLedBlob led_blob = {};
    size_t led_sz = sizeof(led_blob);
    const esp_err_t led_err = nvs_get_blob(handle, kNvsLedKey, &led_blob, &led_sz);

    NvsDmxBlob dmx_blob = {};
    size_t dmx_sz = sizeof(dmx_blob);
    const esp_err_t dmx_err = nvs_get_blob(handle, kNvsDmxKey, &dmx_blob, &dmx_sz);

    NvsSoundBlob snd_blob = {};
    size_t snd_sz = sizeof(snd_blob);
    const esp_err_t snd_err = nvs_get_blob(handle, kNvsSoundKey, &snd_blob, &snd_sz);

    NvsBatBlob bat_blob = {};
    size_t bat_sz = sizeof(bat_blob);
    const esp_err_t bat_err = nvs_get_blob(handle, kNvsBatKey, &bat_blob, &bat_sz);
    nvs_close(handle);

    // A v6 blob is the same layout with only the core parameters: the new ones keep their defaults
    constexpr size_t kV6BlobSize = offsetof(NvsBlob, values) + kCoreParamCount * sizeof(float);
    size_t stored_params = 0;
    if (blob.version == kNvsVersion && sz == sizeof(blob)) {
        stored_params = kParamCount;
    } else if (blob.version == 6U && sz == kV6BlobSize) {
        stored_params = kCoreParamCount;
    }
    if (err != ESP_OK || blob.magic != kNvsMagic || stored_params == 0) {
        return false;
    }

    blob.device_name[kMaxDeviceNameLen] = '\0';
    const std::string clean_name = sanitizeDeviceName(blob.device_name);
    const bool has_peq = (peq_err == ESP_OK && peq_sz == sizeof(peq_blob) &&
                          peq_blob.magic == kNvsPeqMagic && peq_blob.version == kNvsPeqVersion);
    const bool has_led = (led_err == ESP_OK && led_sz == sizeof(led_blob) &&
                          led_blob.magic == kNvsLedMagic && led_blob.version == kNvsLedVersion);
    const bool has_dmx = (dmx_err == ESP_OK && dmx_sz == sizeof(dmx_blob) &&
                          dmx_blob.magic == kNvsDmxMagic && dmx_blob.version == kNvsDmxVersion);

    const bool has_snd = (snd_err == ESP_OK && snd_sz == sizeof(snd_blob) &&
                          snd_blob.magic == kNvsSoundMagic && snd_blob.version == kNvsSoundVersion);
    const bool has_bat = (bat_err == ESP_OK && bat_sz == sizeof(bat_blob) &&
                          bat_blob.magic == kNvsBatMagic && bat_blob.version == kNvsBatVersion);

    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        if (has_snd) {
            sound_enabled_ = (snd_blob.enabled != 0U);
            sound_volume_ = std::min<uint8_t>(snd_blob.volume, 100U);
        }
        pots_enabled_ = (blob.pots_enabled != 0);
        bt_dual_mode_ = (blob.bt_dual_mode != 0);
#if BOARD_HAS_ANALOG_INPUT
        source_mode_ = (blob.source_mode <= 3U)
            ? static_cast<AudioSourceMode>(blob.source_mode)
            : AudioSourceMode::Auto;
#else
        source_mode_ = AudioSourceMode::Bluetooth;
#endif
        codec_cfg_ = sanitizeCodecConfig(blob.codec);
        if (!clean_name.empty()) {
            std::strncpy(device_name_, clean_name.c_str(), kMaxDeviceNameLen);
            device_name_[kMaxDeviceNameLen] = '\0';
        }
        for (size_t i = 0; i < stored_params; ++i) {
            if (std::isfinite(blob.values[i])) {
                values_[i] = clampAndSnap(kDescriptors[i], blob.values[i]);
            }
        }
        if (has_peq) {
            eq_mode_ = (peq_blob.eq_mode != 0U) ? 1U : 0U;
            cal_enabled_ = (peq_blob.cal_enabled != 0U);
            for (size_t i = 0; i < kPeqBandCount; ++i) {
                cal_bands_[i] = sanitizePeqBand(peq_blob.cal_bands[i], i);
                user_peq_bands_[i] = sanitizePeqBand(peq_blob.user_peq_bands[i], i);
            }
        }
        if (has_led) {
            led_cfg_ = sanitizeLedConfig(led_blob.cfg, BOARD_LED_MAX_COUNT);
            if (led_cfg_.mode != static_cast<uint8_t>(LedMode::Off)) {
                last_active_led_mode_ = static_cast<LedMode>(led_cfg_.mode);
            }
        }
        if (has_dmx) {
            dmx_cfg_ = sanitizeDmxConfig(dmx_blob.cfg);
        }
        if (has_bat) {
            bat_cfg_ = sanitizeBatteryConfig(bat_blob.cfg);
        }
        xSemaphoreGive(mutex_);
    }

    reapplyAll();
    ESP_LOGI(TAG, "Loaded NVS config (name='%s', src=%s, pots=%s)",
             device_name_, sourceModeToStr(source_mode_), blob.pots_enabled ? "on" : "off");
    return true;
}

bool ParameterManager::executeCommand(const char* line, std::string& reply) {
    if (!line) {
        reply = "ERR empty";
        return false;
    }

    char buf[160];
    std::strncpy(buf, line, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    char* saveptr = nullptr;
    char* cmd = strtok_r(buf, " \t\r\n", &saveptr);
    if (!cmd) {
        reply.clear();
        return true;
    }

    if (equalsIgnoreCase(cmd, "help") || strcmp(cmd, "?") == 0) {
        reply =
            "Commands:\n"
            "  list                         Show DSP, EQ, source, name & codec\n"
            "  json                         Dump state as JSON\n"
            "  name <bt_name>               Set Bluetooth (A2DP + BLE) name\n"
            "  get <name> | set <name> <v>  Read/write DSP/EQ parameter\n"
            "  vol <0..100>                 DSP output ceiling (expert, %)\n"
            "  comfort <0|1|on|off>         Toggle 3500 Hz anti-fatigue mode\n"
            "  bypass <0|1|on|off>          Toggle DSP bypass\n"
            "  source <auto|bt|aux|mix|next> Select audio input source\n"
            "  mix <bt_0..100> <aux_0..200> Set BT and AUX/Mic mix gains (%)\n"
            "  echo <mix_0..100> [ms]       Set karaoke echo wet (%) and delay\n"
            "  codec_in <lin1|lin2|diff1|diff2>\n"
            "  codec_pga <0..24>            ES8388 input PGA gain (dB, step 3)\n"
            "  codec_out <both|out1|out2>   ES8388 output driver routing\n"
            "  codec_vol <0..100>           ES8388 hardware volume (%)\n"
            "  codec_mute <0|1|on|off>      ES8388 soft-ramp mute\n"
            "  codec_micbias <0|1|on|off>   ES8388 MICBIAS power\n"
            "  pots <0|1|on|off>            Enable/disable ADC potentiometers\n"
            "  preset <flat|small_spk|bookshelf|deep_club|relax|karaoke>\n"
            "  eqmode <0|1|simple|peq15>    Switch 3-band or 15-band user EQ\n"
            "  cal <0|1|on|off>             Enable/disable REW calibration PEQ\n"
            "  peq <cal|eq> <1..15> <pk|ls|hs> <hz> <db> <q> <0|1>\n"
            "  peq_reset <cal|eq> | peq_list <cal|eq>\n"
            "  media [play|pause|toggle|next|prev|stop]  AVRCP control / track info\n"
            "  avol [0..100]                Phone (AVRCP absolute) volume = user volume\n"
            "  led [on|off|mode|bri|color|speed|sens|count|status|reset]\n"
            "  dmx [on|off|sync|bo|bri|strobe|astrobe|flash|color|mh|pt|fix|ch|reset]\n"
            "  btmode [dual|classic]        Show or switch BT mode (saves & reboots)\n"
            "  tone [freq_hz] [ms]          Play direct I2S sine wave (def 440 2000)\n"
            "  regs                         Dump ES8388 hardware I2C registers\n"
            "  power | amp [0|1] | poweroff Power latch & amp switch control (V2)\n"
            "  bat [mode|cells|rtop|step|cal|range|cutoff|led|show|reset]  Battery monitor\n"
            "  sound [on|off|vol <0..100>|boot|shutdown|connect|disconnect|pair]  System chimes\n"
            "  reboot                       Restart ESP32\n"
            "  save | load | reset          Manage NVS config (auto-save 5 s after changes)\n"
            "  serial [set <8 hex>]         Serial number TMMNNNNN (type, model, unit), write-once\n"
            "  heap                         Show free internal heap";
        return true;
    }

    if (equalsIgnoreCase(cmd, "list")) {
        reply = toTable();
        return true;
    }

    if (equalsIgnoreCase(cmd, "json")) {
        reply = toJson();
        return true;
    }

    if (equalsIgnoreCase(cmd, "name")) {
        char* rest = strtok_r(nullptr, "\r\n", &saveptr);
        if (!rest || !setDeviceName(rest, true)) {
            reply = "ERR usage: name <1..24 chars>";
            return false;
        }
        reply = std::string("OK name = ") + deviceName();
        return true;
    }

    if (equalsIgnoreCase(cmd, "get")) {
        char* name = strtok_r(nullptr, " \t\r\n", &saveptr);
        float val = 0.0f;
        if (!name || !getByName(name, val)) {
            reply = "ERR unknown parameter";
            return false;
        }
        char out[64];
        std::snprintf(out, sizeof(out), "%s = %.3f", name, static_cast<double>(val));
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "set")) {
        char* name = strtok_r(nullptr, " \t\r\n", &saveptr);
        char* val_str = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!name || !val_str) {
            reply = "ERR usage: set <name> <val>";
            return false;
        }
        char* endptr = nullptr;
        float v = std::strtof(val_str, &endptr);
        if (endptr == val_str || !std::isfinite(v)) {
            reply = "ERR invalid number";
            return false;
        }
        if (!setByName(name, v, true)) {
            reply = "ERR unknown parameter";
            return false;
        }
        float actual = 0.0f;
        getByName(name, actual);
        char out[64];
        std::snprintf(out, sizeof(out), "OK %s = %.3f", name, static_cast<double>(actual));
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "vol")) {
        char* val_str = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!val_str) {
            reply = "ERR usage: vol <0..100>";
            return false;
        }
        char* endptr = nullptr;
        float v = std::strtof(val_str, &endptr);
        if (endptr == val_str || !std::isfinite(v)) {
            reply = "ERR invalid number";
            return false;
        }
        set(ParamId::MasterVol, v, true);
        char out[48];
        std::snprintf(out, sizeof(out), "OK master_vol = %.0f%%",
                      static_cast<double>(get(ParamId::MasterVol)));
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "comfort")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        bool en = false;
        if (!parseBoolToken(tok, en)) {
            reply = "ERR usage: comfort <0|1|on|off>";
            return false;
        }
        set(ParamId::Comfort, en ? 1.0f : 0.0f, true);
        reply = en ? "OK comfort = ON (anti-fatigue 3500 Hz)" : "OK comfort = OFF";
        return true;
    }

    if (equalsIgnoreCase(cmd, "bypass")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        bool bp = false;
        if (!parseBoolToken(tok, bp)) {
            reply = "ERR usage: bypass <0|1|on|off>";
            return false;
        }
        set(ParamId::Bypass, bp ? 1.0f : 0.0f, true);
        reply = bp ? "OK bypass = 1 (BYPASSED)" : "OK bypass = 0 (ACTIVE)";
        return true;
    }

    if (equalsIgnoreCase(cmd, "source")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            reply = "ERR usage: source <auto|bt|aux|mix|next>";
            return false;
        }
        if (equalsIgnoreCase(tok, "next")) {
            AudioSourceMode next = cycleSourceMode(true);
            reply = std::string("OK source = ") + sourceModeToStr(next);
            return true;
        }
        AudioSourceMode mode = AudioSourceMode::Auto;
        if (equalsIgnoreCase(tok, "auto") || strcmp(tok, "0") == 0) {
            mode = AudioSourceMode::Auto;
        } else if (equalsIgnoreCase(tok, "bt") || equalsIgnoreCase(tok, "bluetooth") || strcmp(tok, "1") == 0) {
            mode = AudioSourceMode::Bluetooth;
        } else if (equalsIgnoreCase(tok, "aux") || equalsIgnoreCase(tok, "line") || strcmp(tok, "2") == 0) {
            mode = AudioSourceMode::Aux;
        } else if (equalsIgnoreCase(tok, "mix") || equalsIgnoreCase(tok, "karaoke") || strcmp(tok, "3") == 0) {
            mode = AudioSourceMode::Mix;
        } else {
            reply = "ERR usage: source <auto|bt|aux|mix|next>";
            return false;
        }
        setSourceMode(mode, true);
        reply = std::string("OK source = ") + sourceModeToStr(sourceMode());
        return true;
    }

    if (equalsIgnoreCase(cmd, "mix")) {
        char* bt_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        char* aux_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!bt_tok || !aux_tok) {
            reply = "ERR usage: mix <bt_0..100> <aux_0..200>";
            return false;
        }
        char* end1 = nullptr;
        char* end2 = nullptr;
        float bt_v = std::strtof(bt_tok, &end1);
        float aux_v = std::strtof(aux_tok, &end2);
        if (end1 == bt_tok || end2 == aux_tok || !std::isfinite(bt_v) || !std::isfinite(aux_v)) {
            reply = "ERR invalid number";
            return false;
        }
        set(ParamId::BtMix, bt_v, false);
        set(ParamId::AuxMix, aux_v, true);
        char out[64];
        std::snprintf(out, sizeof(out), "OK bt_mix = %.0f%% aux_mix = %.0f%%",
                      static_cast<double>(get(ParamId::BtMix)),
                      static_cast<double>(get(ParamId::AuxMix)));
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "echo")) {
        char* mix_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!mix_tok) {
            reply = "ERR usage: echo <mix_0..100> [ms_60..250]";
            return false;
        }
        char* end1 = nullptr;
        float mix_v = std::strtof(mix_tok, &end1);
        if (end1 == mix_tok || !std::isfinite(mix_v)) {
            reply = "ERR invalid number";
            return false;
        }
        char* ms_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (ms_tok) {
            char* end2 = nullptr;
            float ms_v = std::strtof(ms_tok, &end2);
            if (end2 == ms_tok || !std::isfinite(ms_v)) {
                reply = "ERR invalid number";
                return false;
            }
            set(ParamId::EchoMs, ms_v, false);
        }
        set(ParamId::EchoMix, mix_v, true);
        char out[64];
        std::snprintf(out, sizeof(out), "OK echo_mix = %.0f%% echo_ms = %.0f ms",
                      static_cast<double>(get(ParamId::EchoMix)),
                      static_cast<double>(get(ParamId::EchoMs)));
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "codec_in")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            reply = "ERR usage: codec_in <lin1|lin2|diff1|diff2>";
            return false;
        }
        CodecConfig cfg = codecConfig();
        if (equalsIgnoreCase(tok, "lin1") || strcmp(tok, "0") == 0) cfg.input_sel = 0;
        else if (equalsIgnoreCase(tok, "lin2") || strcmp(tok, "1") == 0) cfg.input_sel = 1;
        else if (equalsIgnoreCase(tok, "diff1") || strcmp(tok, "2") == 0) cfg.input_sel = 2;
        else if (equalsIgnoreCase(tok, "diff2") || strcmp(tok, "3") == 0) cfg.input_sel = 3;
        else {
            reply = "ERR usage: codec_in <lin1|lin2|diff1|diff2>";
            return false;
        }
        setCodecConfig(cfg, true);
        reply = std::string("OK codec_in = ") + codecInputToStr(cfg.input_sel);
        return true;
    }

    if (equalsIgnoreCase(cmd, "codec_pga")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            reply = "ERR usage: codec_pga <0..24>";
            return false;
        }
        char* endptr = nullptr;
        long db = std::strtol(tok, &endptr, 10);
        if (endptr == tok) {
            reply = "ERR invalid number";
            return false;
        }
        if (db < 0) db = 0;
        if (db > 24) db = 24;
        CodecConfig cfg = codecConfig();
        cfg.pga_gain_db = es8388_regs::snapPgaGainDb(static_cast<uint8_t>(db));
        setCodecConfig(cfg, true);
        char out[48];
        std::snprintf(out, sizeof(out), "OK codec_pga = %u dB", cfg.pga_gain_db);
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "codec_out")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            reply = "ERR usage: codec_out <both|out1|out2>";
            return false;
        }
        CodecConfig cfg = codecConfig();
        if (equalsIgnoreCase(tok, "both") || strcmp(tok, "0") == 0) cfg.output_sel = 0;
        else if (equalsIgnoreCase(tok, "out1") || strcmp(tok, "1") == 0) cfg.output_sel = 1;
        else if (equalsIgnoreCase(tok, "out2") || strcmp(tok, "2") == 0) cfg.output_sel = 2;
        else {
            reply = "ERR usage: codec_out <both|out1|out2>";
            return false;
        }
        setCodecConfig(cfg, true);
        reply = std::string("OK codec_out = ") + codecOutputToStr(cfg.output_sel);
        return true;
    }

    if (equalsIgnoreCase(cmd, "codec_vol")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            reply = "ERR usage: codec_vol <0..100>";
            return false;
        }
        char* endptr = nullptr;
        long vol = std::strtol(tok, &endptr, 10);
        if (endptr == tok) {
            reply = "ERR invalid number";
            return false;
        }
        if (vol < 0) vol = 0;
        if (vol > 100) vol = 100;
        CodecConfig cfg = codecConfig();
        cfg.volume_pct = static_cast<uint8_t>(vol);
        setCodecConfig(cfg, true);
        char out[48];
        std::snprintf(out, sizeof(out), "OK codec_vol = %u%%", cfg.volume_pct);
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "codec_mute")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        bool m = false;
        if (!parseBoolToken(tok, m)) {
            reply = "ERR usage: codec_mute <0|1|on|off>";
            return false;
        }
        CodecConfig cfg = codecConfig();
        cfg.mute = m;
        setCodecConfig(cfg, true);
        reply = m ? "OK codec_mute = ON" : "OK codec_mute = OFF";
        return true;
    }

    if (equalsIgnoreCase(cmd, "codec_micbias")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        bool mb = false;
        if (!parseBoolToken(tok, mb)) {
            reply = "ERR usage: codec_micbias <0|1|on|off>";
            return false;
        }
        CodecConfig cfg = codecConfig();
        cfg.mic_bias = mb;
        setCodecConfig(cfg, true);
        reply = mb ? "OK codec_micbias = ON" : "OK codec_micbias = OFF";
        return true;
    }

    if (equalsIgnoreCase(cmd, "pots")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        bool en = false;
        if (!parseBoolToken(tok, en)) {
            reply = "ERR usage: pots <0|1|on|off>";
            return false;
        }
        setPotsEnabled(en, true);
        reply = en ? "OK pots = ON" : "OK pots = OFF";
        return true;
    }

    if (equalsIgnoreCase(cmd, "preset")) {
        char* name = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!applyPreset(name, true)) {
            reply = "ERR unknown preset (flat, small_spk, bookshelf, deep_club, relax, karaoke)";
            return false;
        }
        reply = std::string("OK preset ") + name;
        return true;
    }

    if (equalsIgnoreCase(cmd, "save")) {
        reply = saveToNvs() ? "OK saved to NVS" : "ERR save failed";
        return true;
    }

    if (equalsIgnoreCase(cmd, "load")) {
        if (loadFromNvs()) {
            triggerNotify();
            reply = "OK loaded from NVS";
            return true;
        }
        reply = "ERR no valid NVS config";
        return false;
    }

    if (equalsIgnoreCase(cmd, "reset")) {
        resetDefaults(true);
        reply = "OK reset to defaults";
        return true;
    }

    if (equalsIgnoreCase(cmd, "btmode")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            reply = isBtDualMode()
                ? "btmode = dual (A2DP + BLE)"
                : "btmode = classic (A2DP only)";
            return true;
        }
        bool dual = true;
        if (equalsIgnoreCase(tok, "dual") || strcmp(tok, "1") == 0) {
            dual = true;
        } else if (equalsIgnoreCase(tok, "classic") || strcmp(tok, "0") == 0) {
            dual = false;
        } else {
            reply = "ERR usage: btmode [dual|classic]";
            return false;
        }
        setBtDualMode(dual);
        saveToNvs();
        reply = dual
            ? "OK btmode = dual - rebooting..."
            : "OK btmode = classic - rebooting...";
        scheduleRestartMs(250);
        return true;
    }

    if (equalsIgnoreCase(cmd, "reboot")) {
        reply = "OK rebooting...";
        scheduleRestartMs(200);
        return true;
    }

    if (equalsIgnoreCase(cmd, "power") || equalsIgnoreCase(cmd, "poweroff") || equalsIgnoreCase(cmd, "amp")) {
        if (!power_fn_) {
            reply = "ERR power control callback unavailable";
            return false;
        }
        PowerAction act = PowerAction::Status;
        if (equalsIgnoreCase(cmd, "poweroff")) {
            act = PowerAction::Shutdown;
        } else if (equalsIgnoreCase(cmd, "amp")) {
            char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!tok) {
                act = PowerAction::Status;
            } else if (strcmp(tok, "1") == 0 || equalsIgnoreCase(tok, "on")) {
                act = PowerAction::AmpOn;
            } else if (strcmp(tok, "0") == 0 || equalsIgnoreCase(tok, "off")) {
                act = PowerAction::AmpOff;
            } else {
                reply = "ERR usage: amp [0|1|on|off]";
                return false;
            }
        }
        return power_fn_(act, reply, power_ctx_);
    }

    if (equalsIgnoreCase(cmd, "sound")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        bool en = isSystemSoundsEnabled();
        uint8_t vol = systemSoundsVolume();
        char out[64];
        if (!tok) {
            std::snprintf(out, sizeof(out), "sound: %s vol=%u%%", en ? "ON" : "OFF", static_cast<unsigned>(vol));
            reply = out;
            return true;
        }
        bool flag = false;
        if (equalsIgnoreCase(tok, "on") || equalsIgnoreCase(tok, "off")) {
            parseBoolToken(tok, flag);
            setSystemSoundsConfig(flag, vol);
            reply = flag ? "OK sound = ON" : "OK sound = OFF";
            return true;
        }
        if (equalsIgnoreCase(tok, "vol")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endptr = nullptr;
            long v = val ? std::strtol(val, &endptr, 10) : -1;
            if (!val || endptr == val || v < 0 || v > 100) {
                reply = "ERR usage: sound vol <0..100>";
                return false;
            }
            setSystemSoundsConfig(en, static_cast<uint8_t>(v));
            std::snprintf(out, sizeof(out), "OK sound vol = %ld%%", v);
            reply = out;
            return true;
        }
        SystemSound snd = SystemSound::Startup;
        if (!parseSystemSound(tok, snd)) {
            reply = "ERR usage: sound [on|off|vol <0..100>|boot|shutdown|connect|disconnect|pair]";
            return false;
        }
        if (!sound_play_fn_ || !sound_play_fn_(snd, sound_ctx_)) {
            reply = "ERR sound disabled/unavailable";
            return false;
        }
        reply = std::string("OK sound ") + systemSoundToStr(snd);
        return true;
    }

    if (equalsIgnoreCase(cmd, "tone")) {
        if (!tone_fn_) {
            reply = "ERR tone callback unavailable";
            return false;
        }
        uint32_t freq = 440;
        uint32_t ms = 2000;
        if (char* f_tok = strtok_r(nullptr, " \t\r\n", &saveptr)) {
            char* endp = nullptr;
            long v = std::strtol(f_tok, &endp, 10);
            if (endp == f_tok || v <= 0) {
                reply = "ERR usage: tone [freq_hz] [duration_ms]";
                return false;
            }
            freq = static_cast<uint32_t>(v);
        }
        if (char* d_tok = strtok_r(nullptr, " \t\r\n", &saveptr)) {
            char* endp = nullptr;
            long v = std::strtol(d_tok, &endp, 10);
            if (endp == d_tok || v <= 0) {
                reply = "ERR usage: tone [freq_hz] [duration_ms]";
                return false;
            }
            ms = static_cast<uint32_t>(v);
        }
        const bool ok = tone_fn_(freq, ms, tone_ctx_);
        char out[64];
        std::snprintf(out, sizeof(out), ok ? "OK tone %lu Hz (%lu ms)" : "ERR tone failed",
                      static_cast<unsigned long>(freq), static_cast<unsigned long>(ms));
        reply = out;
        return ok;
    }

    if (equalsIgnoreCase(cmd, "regs")) {
        if (!regs_fn_) {
            reply = "ERR regs callback unavailable";
            return false;
        }
        std::string dump;
        const bool ok = regs_fn_(dump, regs_ctx_);
        reply = dump;
        return ok;
    }

    if (equalsIgnoreCase(cmd, "avol")) {
        if (!avrc_volume_fn_ || !media_info_fn_) {
            reply = "ERR media callbacks unavailable";
            return false;
        }
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            const MediaInfo m = media_info_fn_(media_ctx_);
            char out[48];
            std::snprintf(out, sizeof(out), "avol = %u%%", static_cast<unsigned>(m.volume_pct));
            reply = out;
            return true;
        }
        char* endptr = nullptr;
        long v = std::strtol(tok, &endptr, 10);
        if (endptr == tok) {
            reply = "ERR usage: avol [0..100]";
            return false;
        }
        v = std::min(std::max(v, 0L), 100L);
        const bool linked = avrc_volume_fn_(static_cast<uint8_t>(v), media_ctx_);
        char out[64];
        std::snprintf(out, sizeof(out), linked ? "OK avol = %ld%%" : "OK avol = %ld%% (AVRCP not connected)", v);
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "media")) {
        if (!media_cmd_fn_ || !media_info_fn_) {
            reply = "ERR media callbacks unavailable";
            return false;
        }
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            const MediaInfo m = media_info_fn_(media_ctx_);
            char out[384];
            std::snprintf(out, sizeof(out),
                          "AVRCP %s | status=%s | codec=%s\n  title : %s\n  artist: %s\n  album : %s\n  pos %lu / %lu ms",
                          m.avrc_connected ? "connected" : "disconnected",
                          mediaStatusToStr(m.status),
                          m.aac ? "AAC" : "SBC",
                          m.title, m.artist, m.album,
                          static_cast<unsigned long>(m.position_ms),
                          static_cast<unsigned long>(m.duration_ms));
            reply = out;
            return true;
        }
        MediaCommand mc = MediaCommand::Toggle;
        if (equalsIgnoreCase(tok, "play"))                                     mc = MediaCommand::Play;
        else if (equalsIgnoreCase(tok, "pause"))                               mc = MediaCommand::Pause;
        else if (equalsIgnoreCase(tok, "toggle"))                              mc = MediaCommand::Toggle;
        else if (equalsIgnoreCase(tok, "next"))                                mc = MediaCommand::Next;
        else if (equalsIgnoreCase(tok, "prev") || equalsIgnoreCase(tok, "previous")) mc = MediaCommand::Previous;
        else if (equalsIgnoreCase(tok, "stop"))                                mc = MediaCommand::Stop;
        else {
            reply = "ERR usage: media [play|pause|toggle|next|prev|stop]";
            return false;
        }
        if (!media_cmd_fn_(mc, media_ctx_)) {
            reply = "ERR AVRCP not connected";
            return false;
        }
        reply = std::string("OK media ") + tok;
        return true;
    }

    if (equalsIgnoreCase(cmd, "serial")) {
        // 0xTMMNNNNN: T = speaker type, MM = model, NNNNN = unit number (tools/serial_assign.py).
        // shortcut: lives in NVS, so erase-flash wipes it; the tool restores it from its MAC ledger.
        uint32_t sn = 0;
        nvs_handle_t h = 0;
        if (nvs_open(kNvsFactoryNamespace, NVS_READONLY, &h) == ESP_OK) {
            nvs_get_u32(h, "sn", &sn);
            nvs_close(h);
        }
        char* sub = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (sub) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            bool hex8 = equalsIgnoreCase(sub, "set") && val && std::strlen(val) == 8;
            for (int i = 0; hex8 && i < 8; ++i) hex8 = std::isxdigit(static_cast<unsigned char>(val[i])) != 0;
            const uint32_t v = hex8 ? static_cast<uint32_t>(std::strtoul(val, nullptr, 16)) : 0;
            if (v == 0 || v == 0xFFFFFFFFU) {
                reply = "ERR usage: serial [set <8 hex digits>]";
                return false;
            }
            if (sn != 0 && sn != v) {
                reply = "ERR serial already set (write-once)";
                return false;
            }
            esp_err_t err = nvs_open(kNvsFactoryNamespace, NVS_READWRITE, &h);
            if (err == ESP_OK) {
                err = nvs_set_u32(h, "sn", v);
                if (err == ESP_OK) err = nvs_commit(h);
                nvs_close(h);
            }
            if (err != ESP_OK) {
                reply = std::string("ERR serial: ") + esp_err_to_name(err);
                return false;
            }
            sn = v;
        }
        uint8_t mac[6] = {};
        esp_read_mac(mac, ESP_MAC_BT);
        char out[96];
        if (sn == 0) {
            std::snprintf(out, sizeof(out), "serial: none mac=%02X:%02X:%02X:%02X:%02X:%02X",
                          mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        } else {
            std::snprintf(out, sizeof(out), "serial: %08lX type=%lX model=%02lX unit=%lu mac=%02X:%02X:%02X:%02X:%02X:%02X",
                          static_cast<unsigned long>(sn), static_cast<unsigned long>(sn >> 28),
                          static_cast<unsigned long>((sn >> 20) & 0xFFU), static_cast<unsigned long>(sn & 0xFFFFFU),
                          mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        }
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "heap")) {
        char out[96];
        std::snprintf(out, sizeof(out), "Free heap: %lu bytes (min: %lu bytes)",
                      static_cast<unsigned long>(esp_get_free_heap_size()),
                      static_cast<unsigned long>(esp_get_minimum_free_heap_size()));
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "eqmode")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!tok) {
            reply = eqMode() ? "eqmode = 1 (peq15)" : "eqmode = 0 (3-band)";
            return true;
        }
        uint8_t m = 0;
        if (equalsIgnoreCase(tok, "0") || equalsIgnoreCase(tok, "3") || equalsIgnoreCase(tok, "simple")) {
            m = 0;
        } else if (equalsIgnoreCase(tok, "1") || equalsIgnoreCase(tok, "15") || equalsIgnoreCase(tok, "peq15")) {
            m = 1;
        } else {
            reply = "ERR usage: eqmode <0|1|3|15|simple|peq15>";
            return false;
        }
        setEqMode(m, false);
        reply = m ? "OK eqmode = peq15" : "OK eqmode = simple";
        return true;
    }

    if (equalsIgnoreCase(cmd, "cal")) {
        char* tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        bool en = false;
        if (!parseBoolToken(tok, en)) {
            reply = "ERR usage: cal <0|1|on|off>";
            return false;
        }
        setCalEnabled(en, false);
        reply = en ? "OK cal = ON" : "OK cal = OFF";
        return true;
    }

    if (equalsIgnoreCase(cmd, "peq")) {
        char* bank_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        char* idx_tok  = strtok_r(nullptr, " \t\r\n", &saveptr);
        char* type_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        char* freq_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        char* gain_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        char* q_tok    = strtok_r(nullptr, " \t\r\n", &saveptr);
        char* en_tok   = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!bank_tok || !idx_tok || !type_tok || !freq_tok || !gain_tok || !q_tok || !en_tok) {
            reply = "ERR usage: peq <cal|eq> <1..15> <pk|ls|hs> <freq> <gain> <q> <0|1>";
            return false;
        }
        bool is_cal = false;
        if (equalsIgnoreCase(bank_tok, "cal")) is_cal = true;
        else if (equalsIgnoreCase(bank_tok, "eq")) is_cal = false;
        else {
            reply = "ERR bank must be cal or eq";
            return false;
        }
        long band_num = std::strtol(idx_tok, nullptr, 10);
        if (band_num < 1 || band_num > static_cast<long>(kPeqBandCount)) {
            reply = "ERR band must be 1..15";
            return false;
        }
        PeqBandConfig cfg = {};
        if (equalsIgnoreCase(type_tok, "pk")) cfg.type = static_cast<uint8_t>(PeqFilterType::Peaking);
        else if (equalsIgnoreCase(type_tok, "ls")) cfg.type = static_cast<uint8_t>(PeqFilterType::LowShelf);
        else if (equalsIgnoreCase(type_tok, "hs")) cfg.type = static_cast<uint8_t>(PeqFilterType::HighShelf);
        else {
            reply = "ERR type must be pk|ls|hs";
            return false;
        }
        cfg.freq_hz = std::strtof(freq_tok, nullptr);
        cfg.gain_db = std::strtof(gain_tok, nullptr);
        cfg.q       = std::strtof(q_tok, nullptr);
        bool en = false;
        if (!parseBoolToken(en_tok, en)) {
            reply = "ERR enabled must be 0|1";
            return false;
        }
        cfg.enabled = en ? 1U : 0U;
        setPeqBand(is_cal, static_cast<size_t>(band_num - 1), cfg);
        reply = "OK peq";
        return true;
    }

    if (equalsIgnoreCase(cmd, "peq_reset")) {
        char* bank_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!bank_tok || (!equalsIgnoreCase(bank_tok, "cal") && !equalsIgnoreCase(bank_tok, "eq"))) {
            reply = "ERR usage: peq_reset <cal|eq>";
            return false;
        }
        const bool is_cal = equalsIgnoreCase(bank_tok, "cal");
        resetPeqBank(is_cal);
        reply = is_cal ? "OK peq_reset cal" : "OK peq_reset eq";
        return true;
    }

    if (equalsIgnoreCase(cmd, "peq_list")) {
        char* bank_tok = strtok_r(nullptr, " \t\r\n", &saveptr);
        if (!bank_tok || (!equalsIgnoreCase(bank_tok, "cal") && !equalsIgnoreCase(bank_tok, "eq"))) {
            reply = "ERR usage: peq_list <cal|eq>";
            return false;
        }
        const bool is_cal = equalsIgnoreCase(bank_tok, "cal");
        PeqBandConfig snap[kPeqBandCount] = {};
        if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
            std::memcpy(snap, is_cal ? cal_bands_ : user_peq_bands_, sizeof(snap));
            xSemaphoreGive(mutex_);
        }
        std::string out = is_cal ? "CAL PEQ:\n" : "USER PEQ:\n";
        char line[72];
        for (size_t i = 0; i < kPeqBandCount; ++i) {
            const char* t = (snap[i].type == 1U) ? "LS" : ((snap[i].type == 2U) ? "HS" : "PK");
            std::snprintf(line, sizeof(line), "  %2u: %s %s %7.1f Hz %+6.2f dB Q=%.2f\n",
                          static_cast<unsigned>(i + 1),
                          snap[i].enabled ? "ON " : "OFF", t,
                          static_cast<double>(snap[i].freq_hz),
                          static_cast<double>(snap[i].gain_db),
                          static_cast<double>(snap[i].q));
            out += line;
        }
        reply = out;
        return true;
    }

    if (equalsIgnoreCase(cmd, "led")) {
        char* sub = strtok_r(nullptr, " \t\r\n", &saveptr);
        LedConfig cfg = ledConfig();
        if (!sub) {
            char out[128];
            std::snprintf(out, sizeof(out),
                          "led: mode=%s bri=%u%% color=#%02X%02X%02X speed=%u sens=%u count=%u/%u status=%s",
                          ledModeToStr(static_cast<LedMode>(cfg.mode)),
                          static_cast<unsigned>(cfg.brightness),
                          static_cast<unsigned>(cfg.r),
                          static_cast<unsigned>(cfg.g),
                          static_cast<unsigned>(cfg.b),
                          static_cast<unsigned>(cfg.speed),
                          static_cast<unsigned>(cfg.sensitivity),
                          static_cast<unsigned>(cfg.count),
                          static_cast<unsigned>(BOARD_LED_MAX_COUNT),
                          cfg.status_overlay ? "on" : "off");
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "off")) {
            cfg.mode = static_cast<uint8_t>(LedMode::Off);
            setLedConfig(cfg, true);
            reply = "OK led = off";
            return true;
        }
        if (equalsIgnoreCase(sub, "on")) {
            LedMode target = last_active_led_mode_;
            if (target == LedMode::Off) target = LedMode::Status;
            cfg.mode = static_cast<uint8_t>(target);
            setLedConfig(cfg, true);
            reply = std::string("OK led = ") + ledModeToStr(target);
            return true;
        }
        if (equalsIgnoreCase(sub, "reset")) {
            cfg = defaultLedConfig(BOARD_LED_DEFAULT_COUNT, BOARD_LED_DEFAULT_BRIGHTNESS);
            setLedConfig(cfg, true);
            reply = "OK led reset";
            return true;
        }
        if (equalsIgnoreCase(sub, "mode")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            LedMode m = LedMode::Status;
            if (!parseLedMode(val, m)) {
                reply = "ERR usage: led mode <off|status|solid|breath|pulse|vu|spectrum|rainbow>";
                return false;
            }
            cfg.mode = static_cast<uint8_t>(m);
            setLedConfig(cfg, true);
            reply = std::string("OK led mode = ") + ledModeToStr(m);
            return true;
        }
        if (equalsIgnoreCase(sub, "bri") || equalsIgnoreCase(sub, "brightness")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endptr = nullptr;
            long v = val ? std::strtol(val, &endptr, 10) : -1;
            if (!val || endptr == val || v < 0 || v > 100) {
                reply = "ERR usage: led bri <0..100>";
                return false;
            }
            cfg.brightness = static_cast<uint8_t>(v);
            setLedConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK led bri = %u%%", static_cast<unsigned>(cfg.brightness));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "color")) {
            char* t1 = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* t2 = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* t3 = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (t1 && !t2) {
                uint8_t r = 0, g = 0, b = 0;
                if (!parseHexColor(t1, r, g, b)) {
                    reply = "ERR usage: led color <#RRGGBB> | <r g b>";
                    return false;
                }
                cfg.r = r; cfg.g = g; cfg.b = b;
            } else if (t1 && t2 && t3) {
                char* e1 = nullptr; char* e2 = nullptr; char* e3 = nullptr;
                long r = std::strtol(t1, &e1, 10);
                long g = std::strtol(t2, &e2, 10);
                long b = std::strtol(t3, &e3, 10);
                if (e1 == t1 || e2 == t2 || e3 == t3 || r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) {
                    reply = "ERR usage: led color <#RRGGBB> | <0..255 0..255 0..255>";
                    return false;
                }
                cfg.r = static_cast<uint8_t>(r);
                cfg.g = static_cast<uint8_t>(g);
                cfg.b = static_cast<uint8_t>(b);
            } else {
                reply = "ERR usage: led color <#RRGGBB> | <r g b>";
                return false;
            }
            setLedConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK led color = #%02X%02X%02X",
                          static_cast<unsigned>(cfg.r), static_cast<unsigned>(cfg.g), static_cast<unsigned>(cfg.b));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "speed")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endptr = nullptr;
            long v = val ? std::strtol(val, &endptr, 10) : -1;
            if (!val || endptr == val || v < 0 || v > 100) {
                reply = "ERR usage: led speed <0..100>";
                return false;
            }
            cfg.speed = static_cast<uint8_t>(v);
            setLedConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK led speed = %u", static_cast<unsigned>(cfg.speed));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "sens") || equalsIgnoreCase(sub, "sensitivity")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endptr = nullptr;
            long v = val ? std::strtol(val, &endptr, 10) : -1;
            if (!val || endptr == val || v < 0 || v > 100) {
                reply = "ERR usage: led sens <0..100>";
                return false;
            }
            cfg.sensitivity = static_cast<uint8_t>(v);
            setLedConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK led sens = %u", static_cast<unsigned>(cfg.sensitivity));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "count")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endptr = nullptr;
            long v = val ? std::strtol(val, &endptr, 10) : -1;
            if (!val || endptr == val || v < 1 || v > BOARD_LED_MAX_COUNT) {
                reply = "ERR usage: led count <1..120>";
                return false;
            }
            cfg.count = static_cast<uint8_t>(v);
            setLedConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK led count = %u", static_cast<unsigned>(cfg.count));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "status")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            bool st = false;
            if (!parseBoolToken(val, st)) {
                reply = "ERR usage: led status <0|1|on|off>";
                return false;
            }
            cfg.status_overlay = st ? 1U : 0U;
            setLedConfig(cfg, true);
            reply = st ? "OK led status = on" : "OK led status = off";
            return true;
        }
        reply = "ERR usage: led [on|off|mode|bri|color|speed|sens|count|status|reset]";
        return false;
    }

    if (equalsIgnoreCase(cmd, "dmx")) {
        char* sub = strtok_r(nullptr, " \t\r\n", &saveptr);
        DmxConfig cfg = dmxConfig();
        if (!sub) {
            std::string out;
            char hdr[160];
            std::snprintf(hdr, sizeof(hdr),
                          "dmx: %s sync=%s bo=%s bri=%u%% strobe=%u astrobe=%s mh=%s(spd=%u rng=%u) ch=%u",
                          cfg.enabled ? "ON" : "OFF",
                          cfg.sync_led ? "on" : "off",
                          cfg.blackout ? "ON" : "off",
                          static_cast<unsigned>(cfg.brightness),
                          static_cast<unsigned>(cfg.strobe),
                          cfg.audio_strobe ? "on" : "off",
                          dmxMhModeToStr(static_cast<DmxMhMode>(cfg.mh_mode)),
                          static_cast<unsigned>(cfg.mh_speed),
                          static_cast<unsigned>(cfg.mh_range),
                          static_cast<unsigned>(dmxHighestFixtureChannel(cfg)));
            out = hdr;
            char line[64];
            for (size_t i = 0; i < kDmxMaxFixtures; ++i) {
                const auto& f = cfg.fixtures[i];
                if (f.addr == 0U) continue;
                std::snprintf(line, sizeof(line), "\n  F%u: addr=%u %s %s %u%% %s",
                              static_cast<unsigned>(i + 1U),
                              static_cast<unsigned>(f.addr),
                              dmxProfileToStr(static_cast<DmxProfile>(f.profile)),
                              dmxRoleToStr(static_cast<DmxRole>(f.role)),
                              static_cast<unsigned>(f.max_bri),
                              f.enabled ? "on" : "off");
                out += line;
            }
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "on") || equalsIgnoreCase(sub, "off")) {
            cfg.enabled = equalsIgnoreCase(sub, "on") ? 1U : 0U;
            setDmxConfig(cfg, true);
            reply = cfg.enabled ? "OK dmx = ON" : "OK dmx = OFF";
            return true;
        }
        if (equalsIgnoreCase(sub, "sync")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            bool sy = false;
            if (!parseBoolToken(val, sy)) {
                reply = "ERR usage: dmx sync <0|1|on|off>";
                return false;
            }
            cfg.sync_led = sy ? 1U : 0U;
            setDmxConfig(cfg, true);
            reply = sy ? "OK dmx sync = on" : "OK dmx sync = off";
            return true;
        }
        if (equalsIgnoreCase(sub, "bo") || equalsIgnoreCase(sub, "blackout")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!val || equalsIgnoreCase(val, "toggle")) {
                cfg.blackout = cfg.blackout ? 0U : 1U;
            } else {
                bool bo = false;
                if (!parseBoolToken(val, bo)) {
                    reply = "ERR usage: dmx bo <0|1|on|off|toggle>";
                    return false;
                }
                cfg.blackout = bo ? 1U : 0U;
            }
            setDmxConfig(cfg, true);
            reply = cfg.blackout ? "OK dmx blackout = ON" : "OK dmx blackout = OFF";
            return true;
        }
        if (equalsIgnoreCase(sub, "bri") || equalsIgnoreCase(sub, "brightness")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endptr = nullptr;
            long v = val ? std::strtol(val, &endptr, 10) : -1;
            if (!val || endptr == val || v < 0 || v > 100) {
                reply = "ERR usage: dmx bri <0..100>";
                return false;
            }
            cfg.brightness = static_cast<uint8_t>(v);
            setDmxConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK dmx bri = %u%%", static_cast<unsigned>(cfg.brightness));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "strobe")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endptr = nullptr;
            long v = val ? std::strtol(val, &endptr, 10) : -1;
            if (!val || endptr == val || v < 0 || v > 100) {
                reply = "ERR usage: dmx strobe <0..100>";
                return false;
            }
            cfg.strobe = static_cast<uint8_t>(v);
            setDmxConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK dmx strobe = %u", static_cast<unsigned>(cfg.strobe));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "astrobe")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            bool ast = false;
            if (!parseBoolToken(val, ast)) {
                reply = "ERR usage: dmx astrobe <0|1|on|off>";
                return false;
            }
            cfg.audio_strobe = ast ? 1U : 0U;
            setDmxConfig(cfg, true);
            reply = ast ? "OK dmx astrobe = ON" : "OK dmx astrobe = OFF";
            return true;
        }
        if (equalsIgnoreCase(sub, "flash")) {
            if (!dmx_flash_fn_) {
                reply = "ERR dmx flash unavailable";
                return false;
            }
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!val) {
                dmx_flash_fn_(350U, false, false, dmx_ctx_);
                reply = "OK dmx flash 350ms";
            } else if (equalsIgnoreCase(val, "on") || equalsIgnoreCase(val, "hold")) {
                dmx_flash_fn_(5000U, true, false, dmx_ctx_);
                reply = "OK dmx flash ON";
            } else if (equalsIgnoreCase(val, "off") || equalsIgnoreCase(val, "0")) {
                dmx_flash_fn_(0U, false, true, dmx_ctx_);
                reply = "OK dmx flash OFF";
            } else {
                char* endptr = nullptr;
                long ms = std::strtol(val, &endptr, 10);
                if (endptr == val || ms < 50 || ms > 3000) {
                    reply = "ERR usage: dmx flash [on|off|50..3000]";
                    return false;
                }
                dmx_flash_fn_(static_cast<uint16_t>(ms), false, false, dmx_ctx_);
                char out[40];
                std::snprintf(out, sizeof(out), "OK dmx flash %ldms", ms);
                reply = out;
            }
            triggerDmxNotify();
            return true;
        }
        if (equalsIgnoreCase(sub, "color")) {
            char* t1 = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* t2 = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* t3 = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (t1 && !t2) {
                uint8_t r = 0, g = 0, b = 0;
                if (!parseHexColor(t1, r, g, b)) {
                    reply = "ERR usage: dmx color <#RRGGBB> | <r g b>";
                    return false;
                }
                cfg.r = r; cfg.g = g; cfg.b = b;
            } else if (t1 && t2 && t3) {
                long r = std::strtol(t1, nullptr, 10);
                long g = std::strtol(t2, nullptr, 10);
                long b = std::strtol(t3, nullptr, 10);
                if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) {
                    reply = "ERR usage: dmx color <#RRGGBB> | <0..255 0..255 0..255>";
                    return false;
                }
                cfg.r = static_cast<uint8_t>(r);
                cfg.g = static_cast<uint8_t>(g);
                cfg.b = static_cast<uint8_t>(b);
            } else {
                reply = "ERR usage: dmx color <#RRGGBB> | <r g b>";
                return false;
            }
            setDmxConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK dmx color = #%02X%02X%02X",
                          static_cast<unsigned>(cfg.r), static_cast<unsigned>(cfg.g), static_cast<unsigned>(cfg.b));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "mh")) {
            char* mtok = strtok_r(nullptr, " \t\r\n", &saveptr);
            DmxMhMode mm = DmxMhMode::Sweep;
            if (!parseDmxMhMode(mtok, mm)) {
                reply = "ERR usage: dmx mh <static|sweep|circle|fig8|beat|0..4> [speed] [range]";
                return false;
            }
            cfg.mh_mode = static_cast<uint8_t>(mm);
            char* stok = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* rtok = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (stok) {
                long s = std::strtol(stok, nullptr, 10);
                cfg.mh_speed = static_cast<uint8_t>(std::min(100L, std::max(0L, s)));
            }
            if (rtok) {
                long r = std::strtol(rtok, nullptr, 10);
                cfg.mh_range = static_cast<uint8_t>(std::min(100L, std::max(0L, r)));
            }
            setDmxConfig(cfg, true);
            reply = std::string("OK dmx mh = ") + dmxMhModeToStr(mm);
            return true;
        }
        if (equalsIgnoreCase(sub, "pt")) {
            char* ptok = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* ttok = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!ptok || !ttok) {
                reply = "ERR usage: dmx pt <pan_0..255> <tilt_0..255>";
                return false;
            }
            long p = std::strtol(ptok, nullptr, 10);
            long t = std::strtol(ttok, nullptr, 10);
            cfg.mh_pan = static_cast<uint8_t>(std::min(255L, std::max(0L, p)));
            cfg.mh_tilt = static_cast<uint8_t>(std::min(255L, std::max(0L, t)));
            setDmxConfig(cfg, true);
            char out[40];
            std::snprintf(out, sizeof(out), "OK dmx pt = %u %u",
                          static_cast<unsigned>(cfg.mh_pan), static_cast<unsigned>(cfg.mh_tilt));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "fix")) {
            char* itok = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* atok = strtok_r(nullptr, " \t\r\n", &saveptr);
            long idx = itok ? std::strtol(itok, nullptr, 10) : 0;
            if (!itok || !atok || idx < 1 || idx > static_cast<long>(kDmxMaxFixtures)) {
                reply = "ERR usage: dmx fix <1..12> <addr|off> [profile] [role] [bri] [0|1]";
                return false;
            }
            DmxFixture& f = cfg.fixtures[idx - 1];
            if (equalsIgnoreCase(atok, "off") || equalsIgnoreCase(atok, "del") || equalsIgnoreCase(atok, "0")) {
                f = DmxFixture{};
                f.max_bri = 100U;
                setDmxConfig(cfg, true);
                reply = "OK dmx fixture cleared";
                return true;
            }
            long addr = std::strtol(atok, nullptr, 10);
            char* ptok = strtok_r(nullptr, " \t\r\n", &saveptr);
            DmxProfile prof = DmxProfile::Drgb;
            if (addr < 1 || addr > static_cast<long>(kDmxUniverseSize) || !parseDmxProfile(ptok, prof)) {
                reply = "ERR usage: dmx fix <1..12> <1..512> <dim|rgb|rgbw|rgbwa|drgb|drgbw|drgbwa|drgbws|drgbwas|mh9|mh11> [role] [bri] [0|1]";
                return false;
            }
            DmxRole role = DmxRole::All;
            char* rtok = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (rtok && !parseDmxRole(rtok, role)) {
                reply = "ERR unknown dmx role (all|bass|mid|high|left|right|segment)";
                return false;
            }
            char* btok = strtok_r(nullptr, " \t\r\n", &saveptr);
            long mb = btok ? std::strtol(btok, nullptr, 10) : 100L;
            char* etok = strtok_r(nullptr, " \t\r\n", &saveptr);
            bool en = true;
            if (etok && !parseBoolToken(etok, en)) {
                reply = "ERR fixture enable must be 0|1";
                return false;
            }
            f.addr = static_cast<uint16_t>(addr);
            f.profile = static_cast<uint8_t>(prof);
            f.role = static_cast<uint8_t>(role);
            f.max_bri = static_cast<uint8_t>(std::min(100L, std::max(0L, mb)));
            f.enabled = en ? 1U : 0U;
            setDmxConfig(cfg, true);
            reply = "OK dmx fix";
            return true;
        }
        if (equalsIgnoreCase(sub, "ch")) {
            if (!dmx_chan_fn_) {
                reply = "ERR dmx ch unavailable";
                return false;
            }
            char* ctok = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!ctok) {
                reply = "ERR usage: dmx ch <1..512> <0..255> | clear";
                return false;
            }
            if (equalsIgnoreCase(ctok, "clear")) {
                dmx_chan_fn_(0U, -1, dmx_ctx_);
                reply = "OK dmx ch cleared";
                return true;
            }
            char* vtok = strtok_r(nullptr, " \t\r\n", &saveptr);
            long ch = std::strtol(ctok, nullptr, 10);
            long v = vtok ? std::strtol(vtok, nullptr, 10) : -1;
            if (ch < 1 || ch > static_cast<long>(kDmxUniverseSize) || !vtok || v < 0 || v > 255) {
                reply = "ERR usage: dmx ch <1..512> <0..255>";
                return false;
            }
            if (!dmx_chan_fn_(static_cast<uint16_t>(ch), static_cast<int>(v), dmx_ctx_)) {
                reply = "ERR dmx override table full";
                return false;
            }
            char out[40];
            std::snprintf(out, sizeof(out), "OK dmx ch %ld = %ld", ch, v);
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "reset")) {
            cfg = defaultDmxConfig(BOARD_DMX_DEFAULT_BRIGHTNESS);
            if (dmx_chan_fn_) dmx_chan_fn_(0U, -1, dmx_ctx_);
            setDmxConfig(cfg, true);
            reply = "OK dmx reset";
            return true;
        }
        reply = "ERR usage: dmx [on|off|sync|bo|bri|strobe|astrobe|flash|color|mh|pt|fix|ch|reset]";
        return false;
    }

    if (equalsIgnoreCase(cmd, "bat")) {
        char* sub = strtok_r(nullptr, " \t\r\n", &saveptr);
        BatteryConfig cfg = batteryConfig();
        const BatteryState st = bat_state_fn_ ? bat_state_fn_(bat_ctx_) : BatteryState{};
        if (!sub) {
            char out[192];
            if (st.valid && st.display_pct <= 100U) {
                std::snprintf(out, sizeof(out),
                              "bat: %.2fV (%u%%, raw %u%%, pin=%umV) vin=%s mode=%s %uS step=%u%% rtop=%uk cal=%.3f led=%s(%s) cutoff=%s",
                              static_cast<double>(st.vbat_mv) * 0.001,
                              static_cast<unsigned>(st.display_pct),
                              static_cast<unsigned>(st.raw_pct),
                              static_cast<unsigned>(st.pin_mv),
                              st.vin_present ? "OK" : "ABSENT",
                              batteryChemToStr(static_cast<BatteryChemistry>(cfg.chem)),
                              static_cast<unsigned>(cfg.cells),
                              static_cast<unsigned>(cfg.pct_step),
                              static_cast<unsigned>(cfg.r_top_kohm),
                              static_cast<double>(cfg.cal_permille) * 0.001,
                              cfg.led_ind ? "on" : "off",
                              batteryLedStyleToStr(static_cast<BatteryLedStyle>(cfg.led_style)),
                              cfg.cutoff_en ? "on" : "off");
            } else {
                std::snprintf(out, sizeof(out),
                              "bat: N/A (pin=%umV) vin=%s mode=%s %uS step=%u%% rtop=%uk cal=%.3f led=%s(%s) cutoff=%s hw=%u",
                              static_cast<unsigned>(st.pin_mv),
                              st.vin_present ? "OK" : "ABSENT",
                              batteryChemToStr(static_cast<BatteryChemistry>(cfg.chem)),
                              static_cast<unsigned>(cfg.cells),
                              static_cast<unsigned>(cfg.pct_step),
                              static_cast<unsigned>(cfg.r_top_kohm),
                              static_cast<double>(cfg.cal_permille) * 0.001,
                              cfg.led_ind ? "on" : "off",
                              batteryLedStyleToStr(static_cast<BatteryLedStyle>(cfg.led_style)),
                              cfg.cutoff_en ? "on" : "off",
                              BOARD_HAS_VBAT_ADC ? 1U : 0U);
            }
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "mode")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            BatteryChemistry chem = BatteryChemistry::Off;
            if (!parseBatteryChem(val, chem)) {
                reply = "ERR usage: bat mode <off|liion|lifepo4|pb|custom>";
                return false;
            }
            cfg.chem = static_cast<uint8_t>(chem);
            setBatteryConfig(cfg, true);
            const BatteryConfig clean = batteryConfig();
            char out[64];
            std::snprintf(out, sizeof(out), "OK bat mode = %s (%uS)",
                          batteryChemToStr(static_cast<BatteryChemistry>(clean.chem)),
                          static_cast<unsigned>(clean.cells));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "cells")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endp = nullptr;
            long c = val ? std::strtol(val, &endp, 10) : -1;
            if (!val || endp == val || c < 1 || c > 18) {
                reply = "ERR usage: bat cells <2..16>";
                return false;
            }
            cfg.cells = static_cast<uint8_t>(c);
            setBatteryConfig(cfg, true);
            char out[48];
            std::snprintf(out, sizeof(out), "OK bat cells = %u", static_cast<unsigned>(batteryConfig().cells));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "rtop")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* endp = nullptr;
            long r = val ? std::strtol(val, &endp, 10) : -1;
            if (!val || endp == val || r < 10 || r > 2000) {
                reply = "ERR usage: bat rtop <10..2000>";
                return false;
            }
            cfg.r_top_kohm = static_cast<uint16_t>(r);
            setBatteryConfig(cfg, true);
            char out[48];
            std::snprintf(out, sizeof(out), "OK bat rtop = %uk", static_cast<unsigned>(batteryConfig().r_top_kohm));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "step")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!val || (strcmp(val, "1") != 0 && strcmp(val, "5") != 0 && strcmp(val, "10") != 0)) {
                reply = "ERR usage: bat step <1|5|10>";
                return false;
            }
            cfg.pct_step = static_cast<uint8_t>(std::strtol(val, nullptr, 10));
            setBatteryConfig(cfg, true);
            char out[48];
            std::snprintf(out, sizeof(out), "OK bat step = %u%%", static_cast<unsigned>(batteryConfig().pct_step));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "cal")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!val) {
                reply = "ERR usage: bat cal <volts|reset>";
                return false;
            }
            if (equalsIgnoreCase(val, "reset")) {
                cfg.cal_permille = 1000U;
                setBatteryConfig(cfg, true);
                reply = "OK bat cal = 1.000 (reset)";
                return true;
            }
            char* endp = nullptr;
            float volts = std::strtof(val, &endp);
            if (endp == val || !std::isfinite(volts) || volts < 2.0f || volts > 65.0f) {
                reply = "ERR usage: bat cal <volts|reset>";
                return false;
            }
            if (!st.vin_present || st.pin_mv < BOARD_VBAT_VIN_PRESENT_PIN_MV) {
                reply = "ERR no battery/VIN voltage detected";
                return false;
            }
            const uint32_t actual_mv = static_cast<uint32_t>(std::lround(volts * 1000.0f));
            const uint16_t cal = computeCalPermille(actual_mv, st.pin_mv, cfg.r_top_kohm, BOARD_VBAT_R_BOT_KOHM);
            if (cal == 0U) {
                reply = "ERR calibration out of +/-20% range (check rtop)";
                return false;
            }
            cfg.cal_permille = cal;
            setBatteryConfig(cfg, true);
            char out[56];
            std::snprintf(out, sizeof(out), "OK bat cal = %.3f", static_cast<double>(cal) * 0.001);
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "range")) {
            char* tmin = strtok_r(nullptr, " \t\r\n", &saveptr);
            char* tmax = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!tmin || !tmax) {
                reply = "ERR usage: bat range <vmin_v> <vmax_v>";
                return false;
            }
            char* e1 = nullptr;
            char* e2 = nullptr;
            const float vmin = std::strtof(tmin, &e1);
            const float vmax = std::strtof(tmax, &e2);
            if (e1 == tmin || e2 == tmax || !std::isfinite(vmin) || !std::isfinite(vmax) ||
                vmin < 5.0f || vmax > 60.0f || vmax < vmin + 0.5f) {
                reply = "ERR usage: bat range <5..55V> <vmin+0.5..60V>";
                return false;
            }
            cfg.chem = static_cast<uint8_t>(BatteryChemistry::Custom);
            cfg.custom_vmin_mv = static_cast<uint16_t>(std::lround(vmin * 1000.0f));
            cfg.custom_vmax_mv = static_cast<uint16_t>(std::lround(vmax * 1000.0f));
            setBatteryConfig(cfg, true);
            const BatteryConfig clean = batteryConfig();
            char out[72];
            std::snprintf(out, sizeof(out), "OK bat mode=custom range=%.2f..%.2fV",
                          static_cast<double>(clean.custom_vmin_mv) * 0.001,
                          static_cast<double>(clean.custom_vmax_mv) * 0.001);
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "cutoff")) {
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            bool en = false;
            if (!parseBoolToken(val, en)) {
                reply = "ERR usage: bat cutoff <0|1|on|off>";
                return false;
            }
            cfg.cutoff_en = en ? 1U : 0U;
            setBatteryConfig(cfg, true);
            reply = en ? "OK bat cutoff = ON" : "OK bat cutoff = OFF";
            return true;
        }
        if (equalsIgnoreCase(sub, "led")) {
            char* t1 = strtok_r(nullptr, " \t\r\n", &saveptr);
            if (!t1) {
                reply = "ERR usage: bat led <0|1|on|off|bar|solid> [bar|solid]";
                return false;
            }
            if (equalsIgnoreCase(t1, "bar") || equalsIgnoreCase(t1, "solid")) {
                cfg.led_style = equalsIgnoreCase(t1, "solid") ? 1U : 0U;
            } else {
                bool en = false;
                if (!parseBoolToken(t1, en)) {
                    reply = "ERR usage: bat led <0|1|on|off|bar|solid> [bar|solid]";
                    return false;
                }
                cfg.led_ind = en ? 1U : 0U;
                char* t2 = strtok_r(nullptr, " \t\r\n", &saveptr);
                if (t2) {
                    if (equalsIgnoreCase(t2, "bar")) cfg.led_style = 0U;
                    else if (equalsIgnoreCase(t2, "solid")) cfg.led_style = 1U;
                    else {
                        reply = "ERR usage: bat led <0|1|on|off> [bar|solid]";
                        return false;
                    }
                }
            }
            setBatteryConfig(cfg, true);
            char out[56];
            std::snprintf(out, sizeof(out), "OK bat led = %s (%s)",
                          cfg.led_ind ? "on" : "off",
                          batteryLedStyleToStr(static_cast<BatteryLedStyle>(cfg.led_style)));
            reply = out;
            return true;
        }
        if (equalsIgnoreCase(sub, "show")) {
            if (!bat_show_fn_) {
                reply = "ERR bat show unavailable";
                return false;
            }
            char* val = strtok_r(nullptr, " \t\r\n", &saveptr);
            int override_pct = -1;
            if (val) {
                char* endp = nullptr;
                long p = std::strtol(val, &endp, 10);
                if (endp == val || p < 0 || p > 100) {
                    reply = "ERR usage: bat show [0..100]";
                    return false;
                }
                override_pct = static_cast<int>(p);
            }
            bat_show_fn_(override_pct, bat_ctx_);
            reply = "OK bat show";
            return true;
        }
        if (equalsIgnoreCase(sub, "reset")) {
            cfg = defaultBatteryConfig(BOARD_HAS_VBAT_ADC != 0, BOARD_VBAT_R_TOP_DEFAULT_KOHM);
            setBatteryConfig(cfg, true);
            reply = "OK bat reset";
            return true;
        }
        reply = "ERR usage: bat [mode|cells|rtop|step|cal|range|cutoff|led|show|reset]";
        return false;
    }

    reply = "ERR unknown command (try 'help')";
    return false;
}

std::string ParameterManager::mediaToJson() const {
    MediaInfo m;
    if (media_info_fn_) {
        m = media_info_fn_(media_ctx_);
    }
    std::string out;
    out.reserve(512);
    char num[96];
    std::snprintf(num, sizeof(num), "{\"c\":%u,\"s\":%u,",
                  m.avrc_connected ? 1U : 0U, static_cast<unsigned>(m.status));
    out += num;
    out += "\"t\":\"";
    appendJsonEscaped(out, m.title);
    out += "\",\"a\":\"";
    appendJsonEscaped(out, m.artist);
    out += "\",\"al\":\"";
    appendJsonEscaped(out, m.album);
    std::snprintf(num, sizeof(num), "\",\"d\":%lu,\"p\":%lu,\"v\":%u}",
                  static_cast<unsigned long>(m.duration_ms),
                  static_cast<unsigned long>(m.position_ms),
                  static_cast<unsigned>(m.volume_pct));
    out += num;
    return out;
}

std::string ParameterManager::toJson() const {
    float snapshot[kParamCount] = {};
    bool pots = false;
    AudioSourceMode src = AudioSourceMode::Auto;
    CodecConfig codec = {};
    char name_snap[kMaxDeviceNameLen + 1] = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        std::memcpy(snapshot, values_, sizeof(snapshot));
        pots = pots_enabled_;
        src = source_mode_;
        codec = codec_cfg_;
        std::memcpy(name_snap, device_name_, sizeof(name_snap));
        xSemaphoreGive(mutex_);
    }

    const ActiveAudioSource act = active_src_fn_
        ? active_src_fn_(active_src_ctx_)
        : ActiveAudioSource::None;

    char hdr[192];
    std::snprintf(
        hdr, sizeof(hdr),
        "{\"name\":\"%s\",\"pots\":%u,\"src\":%u,\"act\":%u,\"codec\":\"%s\","
        "\"c\":{\"in\":%u,\"pga\":%u,\"out\":%u,\"vol\":%u,\"m\":%u,\"mb\":%u},\"p\":{",
        name_snap,
        pots ? 1U : 0U,
        static_cast<unsigned>(src),
        static_cast<unsigned>(act),
        backendCodecTag(),
        static_cast<unsigned>(codec.input_sel),
        static_cast<unsigned>(codec.pga_gain_db),
        static_cast<unsigned>(codec.output_sel),
        static_cast<unsigned>(codec.volume_pct),
        codec.mute ? 1U : 0U,
        codec.mic_bias ? 1U : 0U);

    std::string out;
    out.reserve(560);

    char num[24];
    auto appendNum = [&](float v) {
        std::snprintf(num, sizeof(num), "%.2f", static_cast<double>(v));
        size_t len = std::strlen(num);
        while (len > 0 && num[len - 1] == '0') {
            --len;
        }
        if (len > 0 && num[len - 1] == '.') {
            --len;
        }
        num[len] = '\0';
        out += num;
    };
    auto appendParams = [&](bool compact) {
        out = hdr;
        if (compact) {
            // Version 2: p is an array in ParamId order; x and precision are unchanged.
            out.back() = '[';
            out.insert(1, "\"v\":2,");
        }
        for (size_t i = 0; i < kCoreParamCount; ++i) {
            if (i > 0) out += ",";
            if (!compact) {
                out += "\"";
                out += kDescriptors[i].name;
                out += "\":";
            }
            appendNum(snapshot[i]);
        }
        out += compact ? "],\"x\":[" : "},\"x\":[";
        for (size_t i = kCoreParamCount; i < kParamCount; ++i) {
            if (i > kCoreParamCount) out += ",";
            appendNum(snapshot[i]);
        }
        out += "]}";
    };
    appendParams(false);
    // ATT notification payload at MTU 512, also fits the GATT attribute limit.
    if (out.size() > 509) appendParams(true);
    return out;
}

std::string ParameterManager::toTable() const {
    float snapshot[kParamCount];
    bool pots = false;
    bool dual = true;
    AudioSourceMode src = AudioSourceMode::Auto;
    CodecConfig codec = {};
    char name_snap[kMaxDeviceNameLen + 1] = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        std::memcpy(snapshot, values_, sizeof(snapshot));
        pots = pots_enabled_;
        dual = bt_dual_mode_;
        src = source_mode_;
        codec = codec_cfg_;
        std::memcpy(name_snap, device_name_, sizeof(name_snap));
        xSemaphoreGive(mutex_);
    }

    const ActiveAudioSource act = active_src_fn_
        ? active_src_fn_(active_src_ctx_)
        : ActiveAudioSource::None;

    char hdr[224];
    std::snprintf(
        hdr, sizeof(hdr),
        "Device: '%s' | bt=%s source=%s (active=%s) backend=%s pots=%s\n"
        "Codec: in=%s pga=%udB out=%s vol=%u%% mute=%s micbias=%s\n"
        "DSP Parameters:\n",
        name_snap, dual ? "dual" : "classic",
        sourceModeToStr(src), activeSourceToStr(act), backendCodecTag(),
        pots ? "ON" : "OFF",
        codecInputToStr(codec.input_sel), codec.pga_gain_db,
        codecOutputToStr(codec.output_sel), codec.volume_pct,
        codec.mute ? "ON" : "OFF", codec.mic_bias ? "ON" : "OFF");

    std::string out(hdr);
    char led_line[112];
    LedConfig led = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        led = led_cfg_;
        xSemaphoreGive(mutex_);
    }
    std::snprintf(led_line, sizeof(led_line),
                  "LED: mode=%s bri=%u%% color=#%02X%02X%02X speed=%u sens=%u count=%u status=%s\n",
                  ledModeToStr(static_cast<LedMode>(led.mode)),
                  static_cast<unsigned>(led.brightness),
                  static_cast<unsigned>(led.r), static_cast<unsigned>(led.g), static_cast<unsigned>(led.b),
                  static_cast<unsigned>(led.speed), static_cast<unsigned>(led.sensitivity),
                  static_cast<unsigned>(led.count), led.status_overlay ? "on" : "off");
    out += led_line;
    DmxConfig dmx = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        dmx = dmx_cfg_;
        xSemaphoreGive(mutex_);
    }
    char dmx_line[96];
    std::snprintf(dmx_line, sizeof(dmx_line),
                  "DMX: %s sync=%s bo=%s bri=%u%% strobe=%u astrobe=%s mh=%s ch=%u\n",
                  dmx.enabled ? "ON" : "OFF", dmx.sync_led ? "on" : "off",
                  dmx.blackout ? "ON" : "off", static_cast<unsigned>(dmx.brightness),
                  static_cast<unsigned>(dmx.strobe), dmx.audio_strobe ? "on" : "off",
                  dmxMhModeToStr(static_cast<DmxMhMode>(dmx.mh_mode)),
                  static_cast<unsigned>(dmxHighestFixtureChannel(dmx)));
    out += dmx_line;
    char snd_line[48];
    std::snprintf(snd_line, sizeof(snd_line), "Sound: %s vol=%u%%\n",
                  isSystemSoundsEnabled() ? "ON" : "OFF", static_cast<unsigned>(systemSoundsVolume()));
    out += snd_line;
    const BatteryConfig bat = batteryConfig();
    char bat_line[96];
    std::snprintf(bat_line, sizeof(bat_line),
                  "Battery: mode=%s %uS step=%u%% rtop=%uk cal=%.3f led=%s(%s) cutoff=%s\n",
                  batteryChemToStr(static_cast<BatteryChemistry>(bat.chem)),
                  static_cast<unsigned>(bat.cells),
                  static_cast<unsigned>(bat.pct_step),
                  static_cast<unsigned>(bat.r_top_kohm),
                  static_cast<double>(bat.cal_permille) * 0.001,
                  bat.led_ind ? "on" : "off",
                  batteryLedStyleToStr(static_cast<BatteryLedStyle>(bat.led_style)),
                  bat.cutoff_en ? "on" : "off");
    out += bat_line;
    char line[96];
    for (size_t i = 0; i < kParamCount; ++i) {
        const auto& d = kDescriptors[i];
        std::snprintf(line, sizeof(line), "  %-13s = %7.2f %-4s  [%.1f .. %.1f]\n",
                      d.name, static_cast<double>(snapshot[i]), d.unit,
                      static_cast<double>(d.min_val), static_cast<double>(d.max_val));
        out += line;
    }
    return out;
}

const ParamDesc* ParameterManager::descriptors() {
    return kDescriptors;
}

const ParamDesc* ParameterManager::findByName(const char* name) {
    if (!name) return nullptr;
    for (size_t i = 0; i < kParamCount; ++i) {
        if (equalsIgnoreCase(name, kDescriptors[i].name)) {
            return &kDescriptors[i];
        }
    }
    return nullptr;
}

const char* ParameterManager::sourceModeToStr(AudioSourceMode m) {
    switch (m) {
        case AudioSourceMode::Auto:      return "auto";
        case AudioSourceMode::Bluetooth: return "bt";
        case AudioSourceMode::Aux:       return "aux";
        case AudioSourceMode::Mix:       return "mix";
        default:                         return "auto";
    }
}

const char* ParameterManager::activeSourceToStr(ActiveAudioSource a) {
    switch (a) {
        case ActiveAudioSource::None:      return "none";
        case ActiveAudioSource::Bluetooth: return "bt";
        case ActiveAudioSource::Aux:       return "aux";
        case ActiveAudioSource::Mix:       return "mix";
        default:                           return "none";
    }
}

const char* ParameterManager::codecInputToStr(uint8_t sel) {
    switch (sel) {
        case 0:  return "lin1";
        case 1:  return "lin2";
        case 2:  return "diff1";
        case 3:  return "diff2";
        default: return "lin1";
    }
}

const char* ParameterManager::codecOutputToStr(uint8_t sel) {
    switch (sel) {
        case 0:  return "both";
        case 1:  return "out1";
        case 2:  return "out2";
        default: return "both";
    }
}

float ParameterManager::clampAndSnap(const ParamDesc& desc, float val) {
    if (!std::isfinite(val)) return desc.default_val;
    float c = std::min(std::max(val, desc.min_val), desc.max_val);
    if (desc.id == ParamId::Bypass || desc.id == ParamId::Comfort || desc.id == ParamId::MicHpf) {
        c = (c >= 0.5f) ? 1.0f : 0.0f;
    }
    return c;
}

CodecConfig ParameterManager::defaultCodecConfig() {
    CodecConfig cfg;
    cfg.input_sel   = BOARD_ES8388_DEFAULT_IN;
    cfg.pga_gain_db = BOARD_ES8388_DEFAULT_PGA;
    cfg.output_sel  = BOARD_ES8388_DEFAULT_OUT;
    cfg.volume_pct  = BOARD_ES8388_DEFAULT_VOL;
    cfg.mute        = (BOARD_ES8388_DEFAULT_MUTE != 0);
    cfg.mic_bias    = (BOARD_ES8388_DEFAULT_MICBIAS != 0);
    return sanitizeCodecConfig(cfg);
}

CodecConfig ParameterManager::sanitizeCodecConfig(CodecConfig cfg) {
    if (cfg.input_sel > 3U) cfg.input_sel = 0U;
    cfg.pga_gain_db = es8388_regs::snapPgaGainDb(cfg.pga_gain_db);
    if (cfg.output_sel > 2U) cfg.output_sel = 0U;
    if (cfg.volume_pct > 100U) cfg.volume_pct = 100U;
    return cfg;
}

std::string ParameterManager::sanitizeDeviceName(const char* raw) {
    if (!raw) return {};
    std::string tmp;
    tmp.reserve(kMaxDeviceNameLen);
    for (const char* p = raw; *p != '\0'; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        // Allow printable ASCII except '"' and '\' so JSON stays strictly valid
        if (c >= 0x20U && c <= 0x7EU && c != '"' && c != '\\') {
            tmp.push_back(static_cast<char>(c));
        }
    }
    // Trim leading/trailing spaces
    const size_t first = tmp.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    const size_t last = tmp.find_last_not_of(' ');
    std::string trimmed = tmp.substr(first, last - first + 1);
    if (trimmed.size() > kMaxDeviceNameLen) {
        trimmed.resize(kMaxDeviceNameLen);
        // Trim any trailing space introduced by truncation
        const size_t tlast = trimmed.find_last_not_of(' ');
        if (tlast == std::string::npos) return {};
        trimmed.resize(tlast + 1);
    }
    return trimmed;
}

void ParameterManager::pushToDsp(const char* label, float val) {
    if (apply_fn_) {
        apply_fn_(label, val, apply_ctx_);
    }
}

void ParameterManager::pushSourceMode(AudioSourceMode mode) {
    if (source_fn_) {
        source_fn_(mode, source_ctx_);
    }
}

void ParameterManager::pushCodecConfig(const CodecConfig& cfg) {
    if (codec_fn_) {
        codec_fn_(cfg, codec_ctx_);
    }
}

void ParameterManager::pushDeviceName(const char* name) {
    if (name_fn_ && name) {
        name_fn_(name, name_ctx_);
    }
}

void ParameterManager::markDirty() {
    int64_t now = esp_timer_get_time();
    if (now == 0) now = 1;
    dirty_since_us_.store(now);
}

bool ParameterManager::hasUnsavedChanges() const {
    return dirty_since_us_.load() != 0;
}

bool ParameterManager::startAutosave(uint32_t delay_ms) {
    if (delay_ms == 0) return true;
    autosave_delay_ms_ = delay_ms;
    // Core 0, low priority: NVS writes never preempt the audio/DSP tasks on Core 1
    return xTaskCreatePinnedToCore(autosaveTaskEntry, "Autosave", 3072, this,
                                   tskIDLE_PRIORITY + 1, nullptr, 0) == pdPASS;
}

void ParameterManager::autosaveTaskEntry(void* arg) {
    auto* self = static_cast<ParameterManager*>(arg);
    const int64_t delay_us = static_cast<int64_t>(self->autosave_delay_ms_) * 1000;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(500));
        const int64_t since = self->dirty_since_us_.load();
        if (since != 0 && (esp_timer_get_time() - since) >= delay_us) {
            if (self->saveToNvs()) {
                ESP_LOGI(TAG, "Auto-saved settings to NVS");
            } else {
                // Avoid hammering flash on persistent errors: retry after another delay
                self->markDirty();
            }
        }
    }
}

void ParameterManager::triggerNotify() {
    if (notify_fn_) {
        notify_fn_(notify_ctx_);
    }
}

void ParameterManager::pushLedConfig(const LedConfig& cfg) {
    if (led_fn_) {
        led_fn_(cfg, led_ctx_);
    }
}

void ParameterManager::triggerLedNotify() {
    if (led_notify_fn_) {
        led_notify_fn_(led_notify_ctx_);
    }
}

LedConfig ParameterManager::ledConfig() const {
    LedConfig cfg = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        cfg = led_cfg_;
        xSemaphoreGive(mutex_);
    }
    return cfg;
}

bool ParameterManager::setLedConfig(const LedConfig& cfg, bool notify) {
    const LedConfig clean = sanitizeLedConfig(cfg, BOARD_LED_MAX_COUNT);
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        led_cfg_ = clean;
        if (clean.mode != static_cast<uint8_t>(LedMode::Off)) {
            last_active_led_mode_ = static_cast<LedMode>(clean.mode);
        }
        xSemaphoreGive(mutex_);
    }
    pushLedConfig(clean);
    markDirty();
    if (notify) {
        triggerLedNotify();
    }
    return true;
}

std::string ParameterManager::ledToJson() const {
    LedConfig cfg = ledConfig();
    char buf[112];
    std::snprintf(buf, sizeof(buf),
                  "{\"m\":%u,\"br\":%u,\"c\":\"#%02X%02X%02X\",\"spd\":%u,\"sens\":%u,\"n\":%u,\"st\":%u,\"max\":%u}",
                  static_cast<unsigned>(cfg.mode),
                  static_cast<unsigned>(cfg.brightness),
                  static_cast<unsigned>(cfg.r),
                  static_cast<unsigned>(cfg.g),
                  static_cast<unsigned>(cfg.b),
                  static_cast<unsigned>(cfg.speed),
                  static_cast<unsigned>(cfg.sensitivity),
                  static_cast<unsigned>(cfg.count),
                  static_cast<unsigned>(cfg.status_overlay),
                  static_cast<unsigned>(BOARD_LED_MAX_COUNT));
    return std::string(buf);
}

void ParameterManager::pushDmxConfig(const DmxConfig& cfg) {
    if (dmx_fn_) {
        dmx_fn_(cfg, dmx_ctx_);
    }
}

void ParameterManager::triggerDmxNotify() {
    if (dmx_notify_fn_) {
        dmx_notify_fn_(dmx_notify_ctx_);
    }
}

DmxConfig ParameterManager::dmxConfig() const {
    DmxConfig cfg = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        cfg = dmx_cfg_;
        xSemaphoreGive(mutex_);
    }
    return cfg;
}

bool ParameterManager::setDmxConfig(const DmxConfig& cfg, bool notify) {
    const DmxConfig clean = sanitizeDmxConfig(cfg);
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        dmx_cfg_ = clean;
        xSemaphoreGive(mutex_);
    }
    pushDmxConfig(clean);
    markDirty();
    if (notify) {
        triggerDmxNotify();
    }
    return true;
}

std::string ParameterManager::dmxToJson() const {
    const DmxConfig cfg = dmxConfig();
    const bool flash = dmx_flash_state_fn_ ? dmx_flash_state_fn_(dmx_ctx_) : false;
    std::string out;
    out.reserve(320);
    char hdr[144];
    std::snprintf(hdr, sizeof(hdr),
                  "{\"en\":%u,\"sy\":%u,\"bo\":%u,\"br\":%u,\"stb\":%u,\"ast\":%u,\"fl\":%u,"
                  "\"mm\":%u,\"ms\":%u,\"mr\":%u,\"mp\":%u,\"mt\":%u,\"c\":\"#%02X%02X%02X\",\"ch\":%u,\"f\":[",
                  static_cast<unsigned>(cfg.enabled),
                  static_cast<unsigned>(cfg.sync_led),
                  static_cast<unsigned>(cfg.blackout),
                  static_cast<unsigned>(cfg.brightness),
                  static_cast<unsigned>(cfg.strobe),
                  static_cast<unsigned>(cfg.audio_strobe),
                  flash ? 1U : 0U,
                  static_cast<unsigned>(cfg.mh_mode),
                  static_cast<unsigned>(cfg.mh_speed),
                  static_cast<unsigned>(cfg.mh_range),
                  static_cast<unsigned>(cfg.mh_pan),
                  static_cast<unsigned>(cfg.mh_tilt),
                  static_cast<unsigned>(cfg.r),
                  static_cast<unsigned>(cfg.g),
                  static_cast<unsigned>(cfg.b),
                  static_cast<unsigned>(dmxHighestFixtureChannel(cfg)));
    out += hdr;
    char item[32];
    for (size_t i = 0; i < kDmxMaxFixtures; ++i) {
        if (i > 0U) out += ",";
        const auto& f = cfg.fixtures[i];
        std::snprintf(item, sizeof(item), "[%u,%u,%u,%u,%u]",
                      static_cast<unsigned>(f.addr),
                      static_cast<unsigned>(f.profile),
                      static_cast<unsigned>(f.role),
                      static_cast<unsigned>(f.max_bri),
                      static_cast<unsigned>(f.enabled));
        out += item;
    }
    out += "]}";
    return out;
}

void ParameterManager::pushBatteryConfig(const BatteryConfig& cfg) {
    if (bat_cfg_fn_) {
        bat_cfg_fn_(cfg, bat_ctx_);
    }
}

void ParameterManager::triggerBatteryNotify() {
    if (bat_notify_fn_) {
        bat_notify_fn_(bat_notify_ctx_);
    }
}

BatteryConfig ParameterManager::batteryConfig() const {
    BatteryConfig cfg = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        cfg = bat_cfg_;
        xSemaphoreGive(mutex_);
    }
    return cfg;
}

bool ParameterManager::setBatteryConfig(const BatteryConfig& cfg, bool notify) {
    const BatteryConfig clean = sanitizeBatteryConfig(cfg);
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        bat_cfg_ = clean;
        xSemaphoreGive(mutex_);
    }
    pushBatteryConfig(clean);
    markDirty();
    if (notify) {
        triggerBatteryNotify();
    }
    return true;
}

std::string ParameterManager::batToJson() const {
    const BatteryConfig cfg = batteryConfig();
    const BatteryState st = bat_state_fn_ ? bat_state_fn_(bat_ctx_) : BatteryState{};
    const int pct  = (st.valid && st.display_pct <= 100U) ? static_cast<int>(st.display_pct) : -1;
    const int rpct = (st.valid && st.raw_pct <= 100U) ? static_cast<int>(st.raw_pct) : -1;
    char buf[200];
    std::snprintf(buf, sizeof(buf),
                  "{\"mv\":%lu,\"pmv\":%u,\"pct\":%d,\"rpct\":%d,\"vin\":%u,\"low\":%u,"
                  "\"ch\":%u,\"s\":%u,\"st\":%u,\"rt\":%u,\"cal\":%u,"
                  "\"li\":%u,\"ls\":%u,\"co\":%u,\"vmin\":%lu,\"vmax\":%lu,\"hw\":%u}",
                  static_cast<unsigned long>(st.vbat_mv),
                  static_cast<unsigned>(st.pin_mv),
                  pct,
                  rpct,
                  st.vin_present ? 1U : 0U,
                  st.low_warning ? 1U : 0U,
                  static_cast<unsigned>(cfg.chem),
                  static_cast<unsigned>(cfg.cells),
                  static_cast<unsigned>(cfg.pct_step),
                  static_cast<unsigned>(cfg.r_top_kohm),
                  static_cast<unsigned>(cfg.cal_permille),
                  static_cast<unsigned>(cfg.led_ind),
                  static_cast<unsigned>(cfg.led_style),
                  static_cast<unsigned>(cfg.cutoff_en),
                  static_cast<unsigned long>(batteryVminMv(cfg)),
                  static_cast<unsigned long>(batteryVmaxMv(cfg)),
                  BOARD_HAS_VBAT_ADC ? 1U : 0U);
    return std::string(buf);
}

uint8_t ParameterManager::eqMode() const {
    uint8_t m = 0;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        m = eq_mode_;
        xSemaphoreGive(mutex_);
    }
    return m;
}

void ParameterManager::setEqMode(uint8_t mode, bool notify) {
    const uint8_t clean = (mode != 0U) ? 1U : 0U;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        eq_mode_ = clean;
        xSemaphoreGive(mutex_);
    }
    if (eq_mode_fn_) eq_mode_fn_(clean, eq_mode_ctx_);
    markDirty();
    if (notify) triggerNotify();
}

bool ParameterManager::isCalEnabled() const {
    bool en = false;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        en = cal_enabled_;
        xSemaphoreGive(mutex_);
    }
    return en;
}

void ParameterManager::setCalEnabled(bool enabled, bool notify) {
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        cal_enabled_ = enabled;
        xSemaphoreGive(mutex_);
    }
    if (cal_enable_fn_) cal_enable_fn_(enabled, cal_enable_ctx_);
    markDirty();
    if (notify) triggerNotify();
}

PeqBandConfig ParameterManager::sanitizePeqBand(PeqBandConfig cfg, size_t idx) {
    static constexpr float kDefFreqs[kPeqBandCount] = {
        25.0f, 40.0f, 63.0f, 100.0f, 160.0f,
        250.0f, 400.0f, 630.0f, 1000.0f, 1600.0f,
        2500.0f, 4000.0f, 6300.0f, 10000.0f, 16000.0f
    };
    if (!std::isfinite(cfg.freq_hz)) cfg.freq_hz = kDefFreqs[idx % kPeqBandCount];
    if (!std::isfinite(cfg.gain_db)) cfg.gain_db = 0.0f;
    if (!std::isfinite(cfg.q)) cfg.q = 1.4f;
    cfg.freq_hz = std::min(std::max(cfg.freq_hz, 20.0f), 20000.0f);
    cfg.gain_db = std::min(std::max(cfg.gain_db, -18.0f), 18.0f);
    cfg.q       = std::min(std::max(cfg.q, 0.2f), 15.0f);
    if (cfg.type > 2U) cfg.type = 0U;
    cfg.enabled = (cfg.enabled != 0U) ? 1U : 0U;
    cfg.reserved[0] = 0U;
    cfg.reserved[1] = 0U;
    return cfg;
}

bool ParameterManager::setPeqBand(bool is_cal, size_t idx, const PeqBandConfig& cfg) {
    if (idx >= kPeqBandCount) return false;
    const PeqBandConfig clean = sanitizePeqBand(cfg, idx);
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        if (is_cal) cal_bands_[idx] = clean;
        else user_peq_bands_[idx] = clean;
        xSemaphoreGive(mutex_);
    }
    if (peq_band_fn_) peq_band_fn_(is_cal, idx, clean, peq_band_ctx_);
    markDirty();
    return true;
}

void ParameterManager::resetPeqBank(bool is_cal) {
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        defaultPeqBands(is_cal ? cal_bands_ : user_peq_bands_);
        xSemaphoreGive(mutex_);
    }
    if (peq_reset_fn_) peq_reset_fn_(is_cal, peq_reset_ctx_);
    markDirty();
}

std::string ParameterManager::peqBankToJsonArray(const PeqBandConfig bands[kPeqBandCount]) {
    std::string out = "[";
    out.reserve(320);
    char num[20];
    auto appendTrim = [&](float v, const char* fmt) {
        std::snprintf(num, sizeof(num), fmt, static_cast<double>(v));
        size_t len = std::strlen(num);
        if (std::strchr(num, '.')) {
            while (len > 0 && num[len - 1] == '0') --len;
            if (len > 0 && num[len - 1] == '.') --len;
        }
        num[len] = '\0';
        out += num;
    };
    for (size_t i = 0; i < kPeqBandCount; ++i) {
        if (i > 0) out += ",";
        out += "[";
        appendTrim(bands[i].freq_hz, "%.1f");
        out += ",";
        appendTrim(bands[i].gain_db, "%.2f");
        out += ",";
        appendTrim(bands[i].q, "%.2f");
        out += ",";
        out += std::to_string(static_cast<unsigned>(bands[i].type));
        out += ",";
        out += bands[i].enabled ? "1" : "0";
        out += "]";
    }
    out += "]";
    return out;
}

std::string ParameterManager::calToJson() const {
    uint8_t eqm = 0;
    bool en = false;
    PeqBandConfig snap[kPeqBandCount] = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        eqm = eq_mode_;
        en = cal_enabled_;
        std::memcpy(snap, cal_bands_, sizeof(snap));
        xSemaphoreGive(mutex_);
    }
    char hdr[32];
    std::snprintf(hdr, sizeof(hdr), "{\"en\":%u,\"eqm\":%u,\"b\":", en ? 1U : 0U, static_cast<unsigned>(eqm));
    return std::string(hdr) + peqBankToJsonArray(snap) + "}";
}

std::string ParameterManager::peqToJson() const {
    PeqBandConfig snap[kPeqBandCount] = {};
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        std::memcpy(snap, user_peq_bands_, sizeof(snap));
        xSemaphoreGive(mutex_);
    }
    return std::string("{\"b\":") + peqBankToJsonArray(snap) + "}";
}

} // namespace a2dp_dsp
