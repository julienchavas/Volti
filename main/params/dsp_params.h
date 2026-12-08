#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "audio/es8388_driver.h"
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
    Count
};

constexpr size_t kParamCount = static_cast<size_t>(ParamId::Count);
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
    bool loadFromNvs();

    /// Executes an ASCII control command (shared by Serial CLI and BLE GATT).
    bool executeCommand(const char* line, std::string& reply);

    std::string toJson() const;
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
    void triggerNotify();

    mutable SemaphoreHandle_t mutex_ = nullptr;
    float values_[kParamCount] = {};
    bool pots_enabled_ = false;
    bool bt_dual_mode_ = true;
    AudioSourceMode source_mode_ = AudioSourceMode::Auto;
    CodecConfig codec_cfg_ = {};
    char device_name_[kMaxDeviceNameLen + 1] = {};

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
};

} // namespace a2dp_dsp
