#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace a2dp_dsp {

enum class BatteryChemistry : uint8_t {
    Off      = 0,
    LiIon    = 1,
    LiFePO4  = 2,
    LeadAcid = 3,
    Custom   = 4
};

enum class BatteryLedStyle : uint8_t {
    Bar   = 0,
    Solid = 1
};

struct BatteryConfig {
    uint8_t  chem           = 1;     // BatteryChemistry
    uint8_t  cells          = 13;    // Series cells (2..13 LiIon, 2..16 LiFePO4, 3/6/12/18 Pb)
    uint8_t  pct_step       = 5;     // Display rounding step: 1, 5, or 10 %
    uint8_t  led_ind        = 1;     // Short power-button press shows LED battery gauge (0|1)
    uint8_t  led_style      = 0;     // BatteryLedStyle: 0=Bar, 1=Solid
    uint8_t  cutoff_en      = 0;     // 0=warning only, 1=10s sustained undervoltage shutdown
    uint16_t r_top_kohm     = 470;   // Upper divider resistor in kOhm (10..2000)
    uint16_t cal_permille   = 1000;  // 1-point multimeter calibration factor (800..1200 => 0.8..1.2)
    uint16_t custom_vmin_mv = 9000;  // Custom empty voltage (mV)
    uint16_t custom_vmax_mv = 12600; // Custom full voltage (mV)
};

struct BatteryState {
    uint32_t vbat_mv          = 0;
    uint16_t pin_mv           = 0;
    uint8_t  raw_pct          = 255; // 0..100, or 255 if Off/unavailable
    uint8_t  display_pct      = 255; // Quantized to 1/5/10%, or 255 if Off/unavailable
    bool     vin_present      = false;
    bool     valid            = false;
    bool     low_warning      = false;
    bool     cutoff_triggered = false;
};

inline BatteryConfig defaultBatteryConfig(bool has_vbat_adc, uint16_t default_r_top = 470) {
    BatteryConfig cfg;
    cfg.chem           = static_cast<uint8_t>(has_vbat_adc ? BatteryChemistry::LiIon : BatteryChemistry::Off);
    cfg.cells          = 13;
    cfg.pct_step       = 5;
    cfg.led_ind        = 1;
    cfg.led_style      = static_cast<uint8_t>(BatteryLedStyle::Bar);
    cfg.cutoff_en      = 0;
    cfg.r_top_kohm     = default_r_top;
    cfg.cal_permille   = 1000;
    cfg.custom_vmin_mv = 9000;
    cfg.custom_vmax_mv = 12600;
    return cfg;
}

inline uint8_t snapLeadAcidCells(uint8_t cells) {
    constexpr uint8_t kAllowed[] = {3, 6, 12, 18};
    uint8_t best = kAllowed[0];
    int best_dist = std::abs(static_cast<int>(cells) - static_cast<int>(best));
    for (uint8_t c : kAllowed) {
        const int d = std::abs(static_cast<int>(cells) - static_cast<int>(c));
        if (d < best_dist) {
            best = c;
            best_dist = d;
        }
    }
    return best;
}

inline BatteryConfig sanitizeBatteryConfig(BatteryConfig cfg) {
    if (cfg.chem > static_cast<uint8_t>(BatteryChemistry::Custom)) {
        cfg.chem = static_cast<uint8_t>(BatteryChemistry::Off);
    }

    const auto chem = static_cast<BatteryChemistry>(cfg.chem);
    switch (chem) {
        case BatteryChemistry::LiIon:
            cfg.cells = static_cast<uint8_t>(std::clamp<int>(cfg.cells, 2, 13));
            break;
        case BatteryChemistry::LiFePO4:
            cfg.cells = static_cast<uint8_t>(std::clamp<int>(cfg.cells, 2, 16));
            break;
        case BatteryChemistry::LeadAcid:
            cfg.cells = snapLeadAcidCells(cfg.cells);
            break;
        case BatteryChemistry::Off:
        case BatteryChemistry::Custom:
        default:
            cfg.cells = static_cast<uint8_t>(std::clamp<int>(cfg.cells, 1, 16));
            break;
    }

    if (cfg.pct_step <= 2U) cfg.pct_step = 1U;
    else if (cfg.pct_step <= 7U) cfg.pct_step = 5U;
    else cfg.pct_step = 10U;

    cfg.led_ind   = (cfg.led_ind != 0U) ? 1U : 0U;
    cfg.cutoff_en = (cfg.cutoff_en != 0U) ? 1U : 0U;
    cfg.led_style = (cfg.led_style <= 1U) ? cfg.led_style : 0U;

    cfg.r_top_kohm   = static_cast<uint16_t>(std::clamp<int>(cfg.r_top_kohm, 10, 2000));
    cfg.cal_permille = static_cast<uint16_t>(std::clamp<int>(cfg.cal_permille, 800, 1200));

    cfg.custom_vmin_mv = static_cast<uint16_t>(std::clamp<int>(cfg.custom_vmin_mv, 5000, 55000));
    const int min_vmax = static_cast<int>(cfg.custom_vmin_mv) + 500;
    cfg.custom_vmax_mv = static_cast<uint16_t>(std::clamp<int>(cfg.custom_vmax_mv, min_vmax, 60000));
    return cfg;
}

inline const char* batteryChemToStr(BatteryChemistry chem) {
    switch (chem) {
        case BatteryChemistry::Off:      return "off";
        case BatteryChemistry::LiIon:    return "liion";
        case BatteryChemistry::LiFePO4:  return "lifepo4";
        case BatteryChemistry::LeadAcid: return "pb";
        case BatteryChemistry::Custom:   return "custom";
        default:                         return "off";
    }
}

inline bool batteryEqIgnoreCase(const char* a, const char* b) {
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

inline bool parseBatteryChem(const char* tok, BatteryChemistry& out) {
    if (!tok) return false;
    if (batteryEqIgnoreCase(tok, "off") || batteryEqIgnoreCase(tok, "mains") || batteryEqIgnoreCase(tok, "0")) {
        out = BatteryChemistry::Off;
        return true;
    }
    if (batteryEqIgnoreCase(tok, "liion") || batteryEqIgnoreCase(tok, "lipo") || batteryEqIgnoreCase(tok, "1")) {
        out = BatteryChemistry::LiIon;
        return true;
    }
    if (batteryEqIgnoreCase(tok, "lifepo4") || batteryEqIgnoreCase(tok, "lfp") || batteryEqIgnoreCase(tok, "2")) {
        out = BatteryChemistry::LiFePO4;
        return true;
    }
    if (batteryEqIgnoreCase(tok, "pb") || batteryEqIgnoreCase(tok, "lead") || batteryEqIgnoreCase(tok, "3")) {
        out = BatteryChemistry::LeadAcid;
        return true;
    }
    if (batteryEqIgnoreCase(tok, "custom") || batteryEqIgnoreCase(tok, "4")) {
        out = BatteryChemistry::Custom;
        return true;
    }
    return false;
}

inline const char* batteryLedStyleToStr(BatteryLedStyle style) {
    return (style == BatteryLedStyle::Solid) ? "solid" : "bar";
}

inline uint32_t batteryVminMv(const BatteryConfig& raw_cfg) {
    const BatteryConfig cfg = sanitizeBatteryConfig(raw_cfg);
    switch (static_cast<BatteryChemistry>(cfg.chem)) {
        case BatteryChemistry::LiIon:    return 3000U * static_cast<uint32_t>(cfg.cells);
        case BatteryChemistry::LiFePO4:  return 2800U * static_cast<uint32_t>(cfg.cells);
        case BatteryChemistry::LeadAcid: return 1750U * static_cast<uint32_t>(cfg.cells);
        case BatteryChemistry::Custom:   return cfg.custom_vmin_mv;
        case BatteryChemistry::Off:
        default:                         return 0U;
    }
}

inline uint32_t batteryVmaxMv(const BatteryConfig& raw_cfg) {
    const BatteryConfig cfg = sanitizeBatteryConfig(raw_cfg);
    switch (static_cast<BatteryChemistry>(cfg.chem)) {
        case BatteryChemistry::LiIon:    return 4200U * static_cast<uint32_t>(cfg.cells);
        case BatteryChemistry::LiFePO4:  return 3450U * static_cast<uint32_t>(cfg.cells);
        case BatteryChemistry::LeadAcid: return 2120U * static_cast<uint32_t>(cfg.cells);
        case BatteryChemistry::Custom:   return cfg.custom_vmax_mv;
        case BatteryChemistry::Off:
        default:                         return 0U;
    }
}

inline uint32_t pinMvToVbatMv(float pin_mv, uint16_t r_top_kohm, uint16_t r_bot_kohm, uint16_t cal_permille) {
    if (pin_mv <= 0.0f || r_bot_kohm == 0U) return 0U;
    const float ratio = static_cast<float>(r_top_kohm + r_bot_kohm) / static_cast<float>(r_bot_kohm);
    const float cal   = static_cast<float>(cal_permille) * 0.001f;
    const float vbat  = pin_mv * ratio * cal;
    return (vbat <= 0.0f) ? 0U : static_cast<uint32_t>(std::lround(vbat));
}

inline uint16_t computeCalPermille(uint32_t actual_vbat_mv, uint16_t pin_mv,
                                   uint16_t r_top_kohm, uint16_t r_bot_kohm) {
    if (pin_mv < 150U) return 0U;
    const uint32_t uncal_mv = pinMvToVbatMv(static_cast<float>(pin_mv), r_top_kohm, r_bot_kohm, 1000U);
    if (uncal_mv < 2000U) return 0U;
    const long cal = std::lround((static_cast<double>(actual_vbat_mv) * 1000.0) / static_cast<double>(uncal_mv));
    if (cal < 800L || cal > 1200L) return 0U;
    return static_cast<uint16_t>(cal);
}

inline float interpBatteryLut(uint32_t mv_per_cell, const uint16_t (*lut)[2], size_t count) {
    if (count == 0U) return 0.0f;
    if (mv_per_cell <= lut[0][0]) return static_cast<float>(lut[0][1]);
    if (mv_per_cell >= lut[count - 1U][0]) return static_cast<float>(lut[count - 1U][1]);
    for (size_t i = 1U; i < count; ++i) {
        if (mv_per_cell <= lut[i][0]) {
            const float x0 = static_cast<float>(lut[i - 1U][0]);
            const float y0 = static_cast<float>(lut[i - 1U][1]);
            const float x1 = static_cast<float>(lut[i][0]);
            const float y1 = static_cast<float>(lut[i][1]);
            const float t  = (static_cast<float>(mv_per_cell) - x0) / (x1 - x0);
            return y0 + t * (y1 - y0);
        }
    }
    return static_cast<float>(lut[count - 1U][1]);
}

inline float vbatToRawPctFloat(uint32_t vbat_mv, const BatteryConfig& raw_cfg) {
    const BatteryConfig cfg = sanitizeBatteryConfig(raw_cfg);
    const auto chem = static_cast<BatteryChemistry>(cfg.chem);
    if (chem == BatteryChemistry::Off) return -1.0f;

    if (chem == BatteryChemistry::Custom) {
        const float vmin = static_cast<float>(cfg.custom_vmin_mv);
        const float vmax = static_cast<float>(cfg.custom_vmax_mv);
        if (vmax <= vmin) return 0.0f;
        const float pct = ((static_cast<float>(vbat_mv) - vmin) / (vmax - vmin)) * 100.0f;
        return std::clamp(pct, 0.0f, 100.0f);
    }

    const uint32_t mv_per_cell = vbat_mv / static_cast<uint32_t>(std::max<uint8_t>(cfg.cells, 1U));

    if (chem == BatteryChemistry::LiIon) {
        static constexpr uint16_t kLiIon[][2] = {
            {3000, 0}, {3300, 5}, {3500, 12}, {3620, 25}, {3700, 40},
            {3780, 55}, {3880, 70}, {4000, 85}, {4100, 94}, {4200, 100}
        };
        return interpBatteryLut(mv_per_cell, kLiIon, sizeof(kLiIon) / sizeof(kLiIon[0]));
    }
    if (chem == BatteryChemistry::LiFePO4) {
        static constexpr uint16_t kLiFePO4[][2] = {
            {2800, 0}, {3000, 5}, {3150, 12}, {3220, 25}, {3260, 40},
            {3290, 60}, {3320, 80}, {3360, 92}, {3450, 100}
        };
        return interpBatteryLut(mv_per_cell, kLiFePO4, sizeof(kLiFePO4) / sizeof(kLiFePO4[0]));
    }
    // LeadAcid
    static constexpr uint16_t kLeadAcid[][2] = {
        {1750, 0}, {1850, 10}, {1930, 25}, {1980, 45},
        {2020, 65}, {2060, 85}, {2120, 100}
    };
    return interpBatteryLut(mv_per_cell, kLeadAcid, sizeof(kLeadAcid) / sizeof(kLeadAcid[0]));
}

class BatteryEstimator {
public:
    void resetDisplay() {
        display_pct_ = 255U;
        low_ms_ = 0U;
    }

    BatteryState update(uint16_t sample_pin_mv,
                        uint32_t dt_ms,
                        const BatteryConfig& raw_cfg,
                        uint16_t r_bot_kohm = 22U,
                        uint16_t vin_present_pin_mv = 150U) {
        const BatteryConfig cfg = sanitizeBatteryConfig(raw_cfg);
        BatteryState st;
        st.pin_mv = sample_pin_mv;
        st.vin_present = (sample_pin_mv >= vin_present_pin_mv);

        if (!initialized_ || !st.vin_present) {
            filtered_pin_mv_ = static_cast<float>(sample_pin_mv);
            initialized_ = true;
        } else {
            const float dt_s = static_cast<float>(dt_ms) * 0.001f;
            const float alpha = 1.0f - std::exp(-dt_s / 3.0f);
            filtered_pin_mv_ += alpha * (static_cast<float>(sample_pin_mv) - filtered_pin_mv_);
        }

        st.vbat_mv = pinMvToVbatMv(filtered_pin_mv_, cfg.r_top_kohm, r_bot_kohm, cfg.cal_permille);
        const float raw_f = vbatToRawPctFloat(st.vbat_mv, cfg);

        if (!st.vin_present || static_cast<BatteryChemistry>(cfg.chem) == BatteryChemistry::Off || raw_f < 0.0f) {
            st.raw_pct = 255U;
            st.display_pct = 255U;
            st.valid = false;
            st.low_warning = false;
            st.cutoff_triggered = false;
            display_pct_ = 255U;
            low_ms_ = 0U;
            return st;
        }

        const int raw_rounded = std::clamp<int>(static_cast<int>(std::lround(raw_f)), 0, 100);
        st.raw_pct = static_cast<uint8_t>(raw_rounded);
        st.valid = true;

        const uint8_t step = cfg.pct_step;
        const int nearest_i = static_cast<int>(std::lround(raw_f / static_cast<float>(step))) * static_cast<int>(step);
        const uint8_t nearest = static_cast<uint8_t>(std::clamp<int>(nearest_i, 0, 100));
        const float margin = (step == 1U) ? 0.4f : ((step == 5U) ? 1.5f : 3.0f);
        const float thresh = static_cast<float>(step) * 0.5f + margin;

        if (display_pct_ > 100U || (display_pct_ % step) != 0U) {
            display_pct_ = nearest;
        } else if (std::fabs(raw_f - static_cast<float>(display_pct_)) >= thresh) {
            display_pct_ = nearest;
        }
        st.display_pct = display_pct_;
        st.low_warning = (raw_f <= 15.0f);

        const uint32_t vmin_mv = batteryVminMv(cfg);
        if (cfg.cutoff_en != 0U && st.vbat_mv < vmin_mv) {
            low_ms_ += dt_ms;
            st.cutoff_triggered = (low_ms_ >= 10000U);
        } else {
            low_ms_ = 0U;
            st.cutoff_triggered = false;
        }
        return st;
    }

private:
    bool     initialized_     = false;
    float    filtered_pin_mv_ = 0.0f;
    uint8_t  display_pct_     = 255U;
    uint32_t low_ms_          = 0U;
};

} // namespace a2dp_dsp
