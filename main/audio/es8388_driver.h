#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

namespace a2dp_dsp {

enum class Es8388Input : uint8_t {
    Lin1  = 0,
    Lin2  = 1,
    Diff1 = 2,
    Diff2 = 3
};

enum class Es8388Output : uint8_t {
    Both = 0,
    Out1 = 1,
    Out2 = 2
};

struct CodecConfig {
    uint8_t input_sel   = 0;   // Es8388Input (0..3)
    uint8_t pga_gain_db = 0;   // 0..24 dB in 3 dB steps
    uint8_t output_sel  = 0;   // Es8388Output (0..2)
    uint8_t volume_pct  = 85;  // 0..100 %
    bool mute           = false;
    bool mic_bias       = false;
};

/// Pure register encoding helpers for ES8388 (shared by driver and host unit tests)
namespace es8388_regs {

constexpr uint8_t REG_CONTROL1     = 0x00;
constexpr uint8_t REG_CONTROL2     = 0x01;
constexpr uint8_t REG_CHIPPOWER    = 0x02;
constexpr uint8_t REG_ADCPOWER     = 0x03;
constexpr uint8_t REG_DACPOWER     = 0x04;
constexpr uint8_t REG_MASTERMODE   = 0x08;
constexpr uint8_t REG_ADCCONTROL1  = 0x09;
constexpr uint8_t REG_ADCCONTROL2  = 0x0A;
constexpr uint8_t REG_ADCCONTROL3  = 0x0B;
constexpr uint8_t REG_ADCCONTROL4  = 0x0C;
constexpr uint8_t REG_ADCCONTROL5  = 0x0D;
constexpr uint8_t REG_ADCCONTROL8  = 0x10;
constexpr uint8_t REG_ADCCONTROL9  = 0x11;
constexpr uint8_t REG_ADCCONTROL10 = 0x12;
constexpr uint8_t REG_DACCONTROL1  = 0x17;
constexpr uint8_t REG_DACCONTROL2  = 0x18;
constexpr uint8_t REG_DACCONTROL3  = 0x19;
constexpr uint8_t REG_DACCONTROL4  = 0x1A;
constexpr uint8_t REG_DACCONTROL5  = 0x1B;
constexpr uint8_t REG_DACCONTROL16 = 0x26;
constexpr uint8_t REG_DACCONTROL17 = 0x27;
constexpr uint8_t REG_DACCONTROL18 = 0x28;
constexpr uint8_t REG_DACCONTROL19 = 0x29;
constexpr uint8_t REG_DACCONTROL20 = 0x2A;
constexpr uint8_t REG_DACCONTROL21 = 0x2B;
constexpr uint8_t REG_DACCONTROL24 = 0x2E; // LOUT1VOL
constexpr uint8_t REG_DACCONTROL25 = 0x2F; // ROUT1VOL
constexpr uint8_t REG_DACCONTROL26 = 0x30; // LOUT2VOL
constexpr uint8_t REG_DACCONTROL27 = 0x31; // ROUT2VOL

inline void encodeInputRegs(Es8388Input in, uint8_t& out_adcctrl2, uint8_t& out_adcctrl3) {
    switch (in) {
        case Es8388Input::Lin1:
            out_adcctrl2 = 0x00;
            out_adcctrl3 = 0x02;
            break;
        case Es8388Input::Lin2:
            out_adcctrl2 = 0x50;
            out_adcctrl3 = 0x02;
            break;
        case Es8388Input::Diff1:
            out_adcctrl2 = 0xF0;
            out_adcctrl3 = 0x02;
            break;
        case Es8388Input::Diff2:
            out_adcctrl2 = 0xF0;
            out_adcctrl3 = 0x82;
            break;
        default:
            out_adcctrl2 = 0x00;
            out_adcctrl3 = 0x02;
            break;
    }
}

inline uint8_t snapPgaGainDb(uint8_t db) {
    if (db > 24) db = 24;
    return static_cast<uint8_t>((db / 3U) * 3U);
}

inline uint8_t encodePgaReg(uint8_t db) {
    const uint8_t step = static_cast<uint8_t>(std::min<unsigned>(db / 3U, 8U));
    return static_cast<uint8_t>((step << 4) | step);
}

inline uint8_t encodeMicBiasReg(bool enable) {
    return enable ? 0x00U : 0x09U;
}

inline uint8_t encodeOutputReg(Es8388Output out) {
    switch (out) {
        case Es8388Output::Both: return 0x3CU;
        case Es8388Output::Out1: return 0x30U;
        case Es8388Output::Out2: return 0x0CU;
        default:                 return 0x3CU;
    }
}

inline void encodeVolumeRegs(uint8_t pct, uint8_t& out_dac_dig, uint8_t& out_ana_vol) {
    if (pct > 100) pct = 100;
    if (pct == 0) {
        out_dac_dig = 0xC0U; // -96 dB digital mute
        out_ana_vol = 0x00U; // -45 dB analog minimum
        return;
    }
    out_dac_dig = 0x00U; // 0 dB digital
    // Map 1..100% -> 0..33 (0x00 = -45 dB .. 0x1E = 0 dB .. 0x21 = +4.5 dB)
    const uint32_t code = ((static_cast<uint32_t>(pct) - 1U) * 33U + 49U) / 99U;
    out_ana_vol = static_cast<uint8_t>(std::min<uint32_t>(code, 0x21U));
}

inline uint8_t encodeMuteReg(bool mute) {
    return mute ? 0x04U : 0x00U; // Clean unmute without soft-ramp delay
}

} // namespace es8388_regs

class Es8388Driver {
public:
    Es8388Driver() = default;
    ~Es8388Driver();

    /// Initializes the I2C master bus and configures the ES8388 codec.
    /// IMPORTANT: Call AFTER I2S TX/MCLK is running so ES8388 receives a stable MCLK.
    bool begin(const CodecConfig& initial_cfg);

    bool applyConfig(const CodecConfig& cfg);
    bool setInput(Es8388Input input);
    bool setPgaGainDb(uint8_t db);
    bool setMicBias(bool enable);
    bool setOutput(Es8388Output output);
    bool setVolumePct(uint8_t pct);
    bool setMute(bool mute);

    bool readReg(uint8_t reg, uint8_t& val);
    bool dumpRegs(std::string& out);
    uint8_t activeAddr() const { return active_addr_; }

    bool isInitialized() const { return initialized_; }

private:
    bool writeReg(uint8_t reg, uint8_t val);

    void* i2c_bus_ = nullptr;
    void* i2c_dev_ = nullptr;
    uint8_t active_addr_ = 0;
    bool initialized_ = false;
};

} // namespace a2dp_dsp
