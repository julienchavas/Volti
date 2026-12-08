#pragma once

#include <cstdint>
#include <string>

#include "params/dsp_params.h"

namespace a2dp_dsp {

class AudioPipeline {
public:
    using SourceChangeFn = void (*)(void* ctx);

    AudioPipeline() = default;
    ~AudioPipeline() = default;

    /// Initializes the Bluetooth controller & Bluedroid stack in Dual-Mode (BTDM)
    /// or Classic-Only mode (releasing BLE memory when dual_mode is false).
    bool initBluetooth(bool dual_mode = true);

    /// Initializes I2S (RXTX when analog input is enabled), ES8388 codec (if selected),
    /// FaustStream<DynamicBassDSP>, AuxAudioTask, and A2DP Sink Queued.
    bool begin(const char* device_name = nullptr, bool dual_mode = true);

    /// Plays a diagnostic stereo sine wave directly to I2S (bypassing A2DP & DSP).
    bool playTestTone(uint32_t freq_hz = 440, uint32_t duration_ms = 2000);

    /// Reads back ES8388 hardware registers over I2C.
    bool dumpCodecRegs(std::string& out);

    /// Updates Classic Bluetooth GAP device name at runtime.
    void setDeviceName(const char* name);

    /// Updates a Faust UI parameter by its exact label name.
    bool setDspParam(const char* label, float value);

    /// Updates source selection mode (Auto / Bluetooth / Aux / Mix).
    void setSourceMode(AudioSourceMode mode);

    /// Applies ES8388 hardware codec settings (no-op for PCM I2S backend).
    void setCodecConfig(const CodecConfig& cfg);

    /// Registers a callback invoked when the active audio source switches (e.g. BT <-> AUX).
    void setSourceChangeNotifyCallback(SourceChangeFn fn, void* ctx);

    ActiveAudioSource activeSource() const;
    bool isA2dpConnected() const;
    uint16_t currentSampleRate() const;
};

} // namespace a2dp_dsp
