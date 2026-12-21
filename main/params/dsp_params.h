#pragma once

#include <cstddef>
#include <atomic>
#include <cstdint>
#include <string>

#include "audio/es8388_driver.h"
#include "audio/media_types.h"
#include "audio/system_sounds.h"
#include "board_config.h"
#include "control/battery_types.h"
#include "dsp/peq_types.h"
#include "led/dmx_types.h"
#include "led/led_types.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace a2dp_dsp {

enum class ParamId : uint8_t {
    Bypass = 0,
    SubFreq,
    BassFreq,
    BassGain,
    HarmDrive,
    HarmMix,
    HarmLo,
    HarmHi,
    DynThresh,
    DynRatio,
    AttMs,
    RelMs,
    OutGain,
    EqBass,
    EqMid,
    EqTreble,
    Comfort,
    ComfortDb,
    ComfortFreq,
    MasterVol,
    BtMix,
    AuxMix,
    MicHpf,
    EchoMix,
    EchoMs,
    // Listening FX & output stage (added in NVS v7, sent as the "x" array of the state JSON)
    Loudness,
    Night,
    Voice,
    Width,
    Xover,
    XoFreq,
    XoDelay,
    Count
};

constexpr size_t kParamCount = static_cast<size_t>(ParamId::Count);
/// Parameters before Loudness: NVS v6 blob, factory presets and the "p" object of the state JSON.
constexpr size_t kCoreParamCount = static_cast<size_t>(ParamId::Loudness);
constexpr size_t kMaxDeviceNameLen = 24;

enum class AudioSourceMode : uint8_t {
    Auto      = 0,
    Bluetooth = 1,
    Aux       = 2,
    Mix       = 3
};

enum class ActiveAudioSource : uint8_t {
    None      = 0,
    Bluetooth = 1,
    Aux       = 2,
    Mix       = 3
};

struct ParamDesc {
    ParamId id;
    const char* name;   // Exact Faust UI label
    float min_val;
    float max_val;
    float default_val;
    float step;
    const char* unit;
};

class ParameterManager {
public:
    using ApplyFn        = void (*)(const char* label, float value, void* ctx);
    using NotifyFn       = void (*)(void* ctx);
    using SourceFn       = void (*)(AudioSourceMode mode, void* ctx);
    using CodecFn        = void (*)(const CodecConfig& cfg, void* ctx);
    using NameFn         = void (*)(const char* name, void* ctx);
    using ActiveSourceFn = ActiveAudioSource (*)(void* ctx);
    using ToneFn         = bool (*)(uint32_t freq_hz, uint32_t duration_ms, void* ctx);
    using RegsFn         = bool (*)(std::string& out, void* ctx);
    using EqModeFn       = void (*)(uint8_t mode, void* ctx);
    using CalEnableFn    = void (*)(bool enabled, void* ctx);
    using PeqBandFn      = void (*)(bool is_cal, size_t idx, const PeqBandConfig& cfg, void* ctx);
    using PeqResetFn     = void (*)(bool is_cal, void* ctx);
    using MediaCmdFn     = bool (*)(MediaCommand cmd, void* ctx);
    using MediaInfoFn    = MediaInfo (*)(void* ctx);
    using AvrcVolumeFn   = bool (*)(uint8_t pct, void* ctx);
    using LedFn          = void (*)(const LedConfig& cfg, void* ctx);
    using DmxFn          = void (*)(const DmxConfig& cfg, void* ctx);
    using DmxFlashFn     = void (*)(uint16_t ms, bool hold, bool stop, void* ctx);
    using DmxChanFn      = bool (*)(uint16_t ch, int val, void* ctx);
    using DmxFlashStateFn = bool (*)(void* ctx);
    enum class PowerAction : uint8_t { Status = 0, AmpOff = 1, AmpOn = 2, Shutdown = 3 };
    using PowerFn        = bool (*)(PowerAction act, std::string& reply, void* ctx);
    using SoundCfgFn     = void (*)(bool enabled, uint8_t volume_pct, void* ctx);
    using SoundPlayFn    = bool (*)(SystemSound snd, void* ctx);
    using BatCfgFn       = void (*)(const BatteryConfig& cfg, void* ctx);
    using BatStateFn     = BatteryState (*)(void* ctx);
    using BatShowFn      = void (*)(int override_pct, void* ctx);

    ParameterManager();
    ~ParameterManager();

    void setApplyCallback(ApplyFn fn, void* ctx);
    void setNotifyCallback(NotifyFn fn, void* ctx);
    void setSourceCallback(SourceFn fn, void* ctx);
    void setCodecCallback(CodecFn fn, void* ctx);
    void setNameCallback(NameFn fn, void* ctx);
    void setActiveSourceGetter(ActiveSourceFn fn, void* ctx);
    void setToneCallback(ToneFn fn, void* ctx);
    void setRegsCallback(RegsFn fn, void* ctx);
    void setEqModeCallback(EqModeFn fn, void* ctx);
    void setCalEnableCallback(CalEnableFn fn, void* ctx);
    void setPeqBandCallback(PeqBandFn fn, void* ctx);
    void setPeqResetCallback(PeqResetFn fn, void* ctx);
    void setMediaCallbacks(MediaCmdFn cmd_fn, MediaInfoFn info_fn, AvrcVolumeFn vol_fn, void* ctx);
    void setLedCallback(LedFn fn, void* ctx);
    void setLedNotifyCallback(NotifyFn fn, void* ctx);
    void setDmxCallbacks(DmxFn cfg_fn, DmxFlashFn flash_fn, DmxChanFn chan_fn, DmxFlashStateFn flash_state_fn, void* ctx);
    void setDmxNotifyCallback(NotifyFn fn, void* ctx);
    void setPowerCallback(PowerFn fn, void* ctx);
    void setSoundCallbacks(SoundCfgFn cfg_fn, SoundPlayFn play_fn, void* ctx);
    void setBatteryCallbacks(BatCfgFn cfg_fn, BatStateFn state_fn, BatShowFn show_fn, void* ctx);
    void setBatteryNotifyCallback(NotifyFn fn, void* ctx);

    bool isSystemSoundsEnabled() const;
    uint8_t systemSoundsVolume() const;
    void setSystemSoundsConfig(bool enabled, uint8_t volume_pct);

    /// Initializes defaults, loads saved NVS state if present, and pushes all parameters to DSP/Audio/Codec.
    bool begin(bool default_pots_enabled);

    /// Re-applies every current parameter to the DSP (e.g. after sample-rate change).
    void reapplyAll();

    bool set(ParamId id, float value, bool notify = true);
    bool setByName(const char* name, float value, bool notify = true);
    float get(ParamId id) const;
    bool getByName(const char* name, float& out_val) const;

    bool isPotsEnabled() const;
    void setPotsEnabled(bool enabled, bool notify = true);

    bool isBtDualMode() const;
    void setBtDualMode(bool dual);

    AudioSourceMode sourceMode() const;
    bool setSourceMode(AudioSourceMode mode, bool notify = true);
    AudioSourceMode cycleSourceMode(bool notify = true);

    CodecConfig codecConfig() const;
    bool setCodecConfig(const CodecConfig& cfg, bool notify = true);

    std::string deviceName() const;
    bool setDeviceName(const char* name, bool notify = true);

    bool applyPreset(const char* preset_name, bool notify = true);
    void resetDefaults(bool notify = true);

    bool saveToNvs();

    /// Starts the background task that saves to NVS delay_ms after the last change.
    bool startAutosave(uint32_t delay_ms);
    bool hasUnsavedChanges() const;
    bool loadFromNvs();

    /// Executes an ASCII control command (shared by Serial CLI and BLE GATT).
    bool executeCommand(const char* line, std::string& reply);

    uint8_t eqMode() const;
    void setEqMode(uint8_t mode, bool notify = true);

    bool isCalEnabled() const;
    void setCalEnabled(bool enabled, bool notify = true);

    bool setPeqBand(bool is_cal, size_t idx, const PeqBandConfig& cfg);
    void resetPeqBank(bool is_cal);

    LedConfig ledConfig() const;
    bool setLedConfig(const LedConfig& cfg, bool notify = true);

    DmxConfig dmxConfig() const;
    bool setDmxConfig(const DmxConfig& cfg, bool notify = true);

    BatteryConfig batteryConfig() const;
    bool setBatteryConfig(const BatteryConfig& cfg, bool notify = true);

    std::string toJson() const;
    std::string calToJson() const;
    std::string peqToJson() const;
    std::string ledToJson() const;
    std::string dmxToJson() const;
    std::string batToJson() const;
    /// AVRCP track metadata & playback status (separate BLE characteristic, <= 509 bytes).
    std::string mediaToJson() const;
    std::string toTable() const;

    static const ParamDesc* descriptors();
    static const ParamDesc* findByName(const char* name);
    static const char* sourceModeToStr(AudioSourceMode m);
    static const char* activeSourceToStr(ActiveAudioSource a);
    static const char* codecInputToStr(uint8_t sel);
    static const char* codecOutputToStr(uint8_t sel);

private:
    static float clampAndSnap(const ParamDesc& desc, float val);
    static CodecConfig defaultCodecConfig();
    static CodecConfig sanitizeCodecConfig(CodecConfig cfg);
    static std::string sanitizeDeviceName(const char* raw);
    void pushToDsp(const char* label, float val);
    void pushSourceMode(AudioSourceMode mode);
    void pushCodecConfig(const CodecConfig& cfg);
    void pushDeviceName(const char* name);
    void pushLedConfig(const LedConfig& cfg);
    void pushDmxConfig(const DmxConfig& cfg);
    void pushBatteryConfig(const BatteryConfig& cfg);
    void triggerNotify();
    void triggerLedNotify();
    void triggerDmxNotify();
    void triggerBatteryNotify();
    void markDirty();
    static void autosaveTaskEntry(void* arg);
    static PeqBandConfig sanitizePeqBand(PeqBandConfig cfg, size_t idx);
    static std::string peqBankToJsonArray(const PeqBandConfig bands[kPeqBandCount]);

    mutable SemaphoreHandle_t mutex_ = nullptr;
    std::atomic<int64_t> dirty_since_us_{0};  // 0 = clean, else time of last change
    uint32_t autosave_delay_ms_ = 0;
    float values_[kParamCount] = {};
    bool pots_enabled_ = false;
    bool bt_dual_mode_ = true;
    AudioSourceMode source_mode_ = AudioSourceMode::Auto;
    CodecConfig codec_cfg_ = {};
    char device_name_[kMaxDeviceNameLen + 1] = {};
    uint8_t eq_mode_ = 0;
    bool cal_enabled_ = false;
    PeqBandConfig cal_bands_[kPeqBandCount] = {};
    PeqBandConfig user_peq_bands_[kPeqBandCount] = {};
    LedConfig led_cfg_ = {};
    LedMode last_active_led_mode_ = LedMode::Status;
    DmxConfig dmx_cfg_ = {};

    ApplyFn apply_fn_ = nullptr;
    void* apply_ctx_ = nullptr;

    NotifyFn notify_fn_ = nullptr;
    void* notify_ctx_ = nullptr;

    SourceFn source_fn_ = nullptr;
    void* source_ctx_ = nullptr;

    CodecFn codec_fn_ = nullptr;
    void* codec_ctx_ = nullptr;

    NameFn name_fn_ = nullptr;
    void* name_ctx_ = nullptr;

    ActiveSourceFn active_src_fn_ = nullptr;
    void* active_src_ctx_ = nullptr;

    ToneFn tone_fn_ = nullptr;
    void* tone_ctx_ = nullptr;

    RegsFn regs_fn_ = nullptr;
    void* regs_ctx_ = nullptr;

    EqModeFn eq_mode_fn_ = nullptr;
    void* eq_mode_ctx_ = nullptr;

    CalEnableFn cal_enable_fn_ = nullptr;
    void* cal_enable_ctx_ = nullptr;

    PeqBandFn peq_band_fn_ = nullptr;
    void* peq_band_ctx_ = nullptr;

    PeqResetFn peq_reset_fn_ = nullptr;
    void* peq_reset_ctx_ = nullptr;

    MediaCmdFn media_cmd_fn_ = nullptr;
    MediaInfoFn media_info_fn_ = nullptr;
    AvrcVolumeFn avrc_volume_fn_ = nullptr;
    void* media_ctx_ = nullptr;

    LedFn led_fn_ = nullptr;
    void* led_ctx_ = nullptr;

    NotifyFn led_notify_fn_ = nullptr;
    void* led_notify_ctx_ = nullptr;

    DmxFn dmx_fn_ = nullptr;
    DmxFlashFn dmx_flash_fn_ = nullptr;
    DmxChanFn dmx_chan_fn_ = nullptr;
    DmxFlashStateFn dmx_flash_state_fn_ = nullptr;
    void* dmx_ctx_ = nullptr;

    NotifyFn dmx_notify_fn_ = nullptr;
    void* dmx_notify_ctx_ = nullptr;

    PowerFn power_fn_ = nullptr;
    void* power_ctx_ = nullptr;

    bool sound_enabled_ = (A2DP_DSP_ENABLE_SYSTEM_SOUNDS != 0);
    uint8_t sound_volume_ = BOARD_SYSTEM_SOUND_DEFAULT_VOL;
    SoundCfgFn sound_cfg_fn_ = nullptr;
    SoundPlayFn sound_play_fn_ = nullptr;
    void* sound_ctx_ = nullptr;

    BatteryConfig bat_cfg_ = {};
    BatCfgFn bat_cfg_fn_ = nullptr;
    BatStateFn bat_state_fn_ = nullptr;
    BatShowFn bat_show_fn_ = nullptr;
    void* bat_ctx_ = nullptr;
    NotifyFn bat_notify_fn_ = nullptr;
    void* bat_notify_ctx_ = nullptr;
};

} // namespace a2dp_dsp
