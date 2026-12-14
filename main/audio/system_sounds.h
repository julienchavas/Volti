#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace a2dp_dsp {

enum class SystemSound : uint8_t {
    Startup = 0,
    Shutdown = 1,
    Connect = 2,
    Disconnect = 3,
    Pairing = 4,
    Count = 5
};

struct ToneNote {
    uint16_t start_ms;
    uint16_t dur_ms;
    float freq_hz;
    float gain;
};

constexpr size_t kSystemSoundMaxNotes = 4;

struct SystemSoundSpec {
    const ToneNote* notes;
    uint8_t count;
    uint16_t total_ms;
};

namespace sysnd {

constexpr ToneNote kStartup[] = {
    {0, 260, 523.25f, 0.72f}, {95, 270, 659.25f, 0.78f},
    {190, 280, 783.99f, 0.85f}, {285, 375, 1046.50f, 0.92f}};
constexpr ToneNote kShutdown[] = {
    {0, 230, 783.99f, 0.80f}, {105, 240, 659.25f, 0.75f},
    {210, 250, 523.25f, 0.72f}, {315, 325, 392.00f, 0.70f}};
constexpr ToneNote kConnect[] = {{0, 200, 659.25f, 0.78f}, {105, 255, 880.00f, 0.90f}};
constexpr ToneNote kDisconnect[] = {{0, 200, 698.46f, 0.78f}, {115, 265, 523.25f, 0.76f}};
constexpr ToneNote kPairing[] = {
    {0, 150, 587.33f, 0.75f}, {95, 160, 783.99f, 0.82f}, {190, 260, 987.77f, 0.88f}};

constexpr SystemSoundSpec kSpecs[static_cast<size_t>(SystemSound::Count)] = {
    {kStartup, 4, 660},
    {kShutdown, 4, 640},
    {kConnect, 2, 360},
    {kDisconnect, 2, 380},
    {kPairing, 3, 450},
};

constexpr bool specsValid() {
    for (const auto& s : kSpecs) {
        if (s.count < 1 || s.count > kSystemSoundMaxNotes || s.total_ms == 0) return false;
        for (uint8_t i = 0; i < s.count; ++i) {
            if (s.notes[i].start_ms + s.notes[i].dur_ms > s.total_ms) return false;
        }
    }
    return true;
}
static_assert(specsValid(), "invalid system sound spec");

} // namespace sysnd

/// Soft multi-note chime synthesizer (no audio file in flash, click-free envelopes).
class SystemSoundRenderer {
public:
    void reset(SystemSound snd, int sample_rate, uint8_t volume_pct) {
        const size_t idx = static_cast<size_t>(snd);
        spec_ = (idx < static_cast<size_t>(SystemSound::Count)) ? &sysnd::kSpecs[idx] : nullptr;
        fs_ = (sample_rate > 0) ? static_cast<float>(sample_rate) : 44100.0f;
        if (volume_pct > 100) volume_pct = 100;
        scale_ = (static_cast<float>(volume_pct) / 100.0f) * 8192.0f;
        frame_ = 0;
        for (auto& p : phase_) p = 0.0f;
        total_frames_ = spec_ ? static_cast<uint32_t>((static_cast<uint64_t>(spec_->total_ms) * static_cast<uint32_t>(fs_)) / 1000ULL) : 0U;
    }

    /// Renders up to max_frames stereo frames; returns 0 when finished (or volume is 0).
    size_t render(int16_t* stereo_pcm, size_t max_frames) {
        if (!spec_ || scale_ <= 0.0f || !stereo_pcm) return 0;
        constexpr float kPi = 3.14159265358979f;
        constexpr float kTwoPi = 6.28318530717959f;
        size_t n = 0;
        while (n < max_frames && frame_ < total_frames_) {
            const float t_ms = (static_cast<float>(frame_) * 1000.0f) / fs_;
            float sum = 0.0f;
            for (uint8_t i = 0; i < spec_->count; ++i) {
                const ToneNote& nt = spec_->notes[i];
                const float local_ms = t_ms - static_cast<float>(nt.start_ms);
                if (local_ms < 0.0f || local_ms >= static_cast<float>(nt.dur_ms)) continue;
                const float t = local_ms * 0.001f;
                const float dur_s = static_cast<float>(nt.dur_ms) * 0.001f;
                float env = 1.0f;
                if (t < 0.008f) env = 0.5f * (1.0f - std::cos(kPi * t / 0.008f));
                env *= std::exp(-t / (0.45f * dur_s));
                const float left_s = dur_s - t;
                if (left_s < 0.025f) env *= 0.5f * (1.0f - std::cos(kPi * left_s / 0.025f));
                const float p = phase_[i];
                const float tone = (std::sin(p) + 0.18f * std::sin(2.0f * p) + 0.05f * std::sin(3.0f * p)) * (1.0f / 1.23f);
                sum += tone * env * nt.gain;
                float np = p + kTwoPi * nt.freq_hz / fs_;
                if (np >= kTwoPi) np -= kTwoPi;
                phase_[i] = np;
            }
            const float v = std::tanh(sum * 0.85f) * scale_;
            const int16_t s = static_cast<int16_t>(v);
            stereo_pcm[n * 2U] = s;
            stereo_pcm[n * 2U + 1U] = s;
            ++n;
            ++frame_;
        }
        return n;
    }

private:
    const SystemSoundSpec* spec_ = nullptr;
    float fs_ = 44100.0f;
    float scale_ = 0.0f;
    uint32_t frame_ = 0;
    uint32_t total_frames_ = 0;
    float phase_[kSystemSoundMaxNotes] = {};
};

inline const char* systemSoundToStr(SystemSound snd) {
    switch (snd) {
        case SystemSound::Startup:    return "boot";
        case SystemSound::Shutdown:   return "off";
        case SystemSound::Connect:    return "connect";
        case SystemSound::Disconnect: return "disconnect";
        case SystemSound::Pairing:    return "pair";
        default:                      return "?";
    }
}

inline bool sysSoundEq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        const char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + 32) : *a;
        const char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + 32) : *b;
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

inline bool parseSystemSound(const char* tok, SystemSound& out) {
    struct Alias { const char* name; SystemSound snd; };
    static const Alias kAliases[] = {
        {"boot", SystemSound::Startup},       {"startup", SystemSound::Startup},
        {"on", SystemSound::Startup},         {"off", SystemSound::Shutdown},
        {"shutdown", SystemSound::Shutdown},  {"connect", SystemSound::Connect},
        {"conn", SystemSound::Connect},       {"disconnect", SystemSound::Disconnect},
        {"disc", SystemSound::Disconnect},    {"pair", SystemSound::Pairing},
        {"pairing", SystemSound::Pairing},
    };
    for (const auto& a : kAliases) {
        if (sysSoundEq(tok, a.name)) {
            out = a.snd;
            return true;
        }
    }
    return false;
}

} // namespace a2dp_dsp
