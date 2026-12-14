#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "audio/media_types.h"
#include "audio/system_sounds.h"
#include "dsp/peq_types.h"
#include "led/led_types.h"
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

    /// Plays a system chime. sync=false queues it (safe from any task); sync=true blocks until played.
    bool playSystemSound(SystemSound snd, bool sync = false);

    /// Enables/disables system chimes and sets their volume (0..100 %).
    void setSystemSoundsConfig(bool enabled, uint8_t volume_pct);

    /// Reads back ES8388 hardware registers over I2C.
    bool dumpCodecRegs(std::string& out);

    /// Updates Classic Bluetooth GAP device name at runtime.
    void setDeviceName(const char* name);

    /// Updates a Faust UI parameter by its exact label name.
    bool setDspParam(const char* label, float value);

    /// Switches user EQ mode (0 = 3-band, 1 = 15-band PEQ).
    void setEqMode(uint8_t mode);

    /// Enables or disables the 15-band acoustic calibration (REW) stage.
    void setCalEnabled(bool enabled);

    /// Updates a single band in either the Calibration (is_cal=true) or User 15-band PEQ bank.
    void setPeqBand(bool is_cal, size_t idx, const PeqBandConfig& cfg);

    /// Resets all 15 bands in Calibration or User PEQ bank to flat 0 dB.
    void resetPeqBank(bool is_cal);

    /// Updates source selection mode (Auto / Bluetooth / Aux / Mix).
    void setSourceMode(AudioSourceMode mode);

    /// Applies ES8388 hardware codec settings (no-op for PCM I2S backend).
    void setCodecConfig(const CodecConfig& cfg);

    /// Registers a callback invoked when the active audio source switches (e.g. BT <-> AUX).
    void setSourceChangeNotifyCallback(SourceChangeFn fn, void* ctx);

    /// Registers a callback invoked when AVRCP media state changes (track, status, position).
    void setMediaChangeNotifyCallback(SourceChangeFn fn, void* ctx);

    /// Sends an AVRCP passthrough command to the phone. Returns false if AVRCP is not connected.
    bool mediaCommand(MediaCommand cmd);

    /// Thread-safe snapshot of the current AVRCP track metadata & playback status.
    MediaInfo mediaInfo() const;

    /// Sets the AVRCP absolute volume (0..100 %) and notifies the phone so its slider follows.
    bool setAvrcVolumePct(uint8_t pct);

    ActiveAudioSource activeSource() const;
    LedAudioMetrics audioMetrics() const;
    bool isA2dpConnected() const;
    uint16_t currentSampleRate() const;
};

} // namespace a2dp_dsp
