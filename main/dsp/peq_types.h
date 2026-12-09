#pragma once

#include <cstddef>
#include <cstdint>

namespace a2dp_dsp {

constexpr size_t kPeqBandCount = 15;

enum class PeqFilterType : uint8_t {
    Peaking   = 0,
    LowShelf  = 1,
    HighShelf = 2
};

struct PeqBandConfig {
    float freq_hz;
    float gain_db;
    float q;
    uint8_t type;
    uint8_t enabled;
    uint8_t reserved[2];
};

inline void defaultPeqBands(PeqBandConfig out[kPeqBandCount]) {
    static constexpr float kIsoFreqs[kPeqBandCount] = {
        25.0f, 40.0f, 63.0f, 100.0f, 160.0f,
        250.0f, 400.0f, 630.0f, 1000.0f, 1600.0f,
        2500.0f, 4000.0f, 6300.0f, 10000.0f, 16000.0f
    };
    for (size_t i = 0; i < kPeqBandCount; ++i) {
        out[i].freq_hz     = kIsoFreqs[i];
        out[i].gain_db     = 0.0f;
        out[i].q           = 1.4f;
        out[i].type        = static_cast<uint8_t>(PeqFilterType::Peaking);
        out[i].enabled     = 1U;
        out[i].reserved[0] = 0U;
        out[i].reserved[1] = 0U;
    }
}

} // namespace a2dp_dsp
