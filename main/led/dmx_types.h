#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "led/led_types.h"

namespace a2dp_dsp {

constexpr size_t kDmxMaxFixtures = 12U;
constexpr size_t kDmxUniverseSize = 512U;

enum class DmxProfile : uint8_t {
    Dim     = 0,  // 1 ch: Dim
    Rgb     = 1,  // 3 ch: R, G, B
    Rgbw    = 2,  // 4 ch: R, G, B, W
    Rgbwa   = 3,  // 5 ch: R, G, B, W, A
    Drgb    = 4,  // 4 ch: Dim, R, G, B
    Drgbw   = 5,  // 5 ch: Dim, R, G, B, W
    Drgbwa  = 6,  // 6 ch: Dim, R, G, B, W, A
    Drgbws  = 7,  // 6 ch: Dim, R, G, B, W, Strobe
    Drgbwas = 8,  // 7 ch: Dim, R, G, B, W, A, Strobe
    Mh9     = 9,  // 9 ch: Pan, Tilt, Speed, Dim, Strobe, R, G, B, W
    Mh11    = 10, // 11 ch: Pan, PanFine, Tilt, TiltFine, Speed, Dim, Strobe, R, G, B, W
    Count   = 11
};

enum class DmxRole : uint8_t {
    All     = 0,
    Bass    = 1,
    Mid     = 2,
    High    = 3,
    Left    = 4,
    Right   = 5,
    Segment = 6,
    Count   = 7
};

enum class DmxMhMode : uint8_t {
    Static = 0,
    Sweep  = 1,
    Circle = 2,
    Fig8   = 3,
    Beat   = 4,
    Count  = 5
};

struct DmxFixture {
    uint16_t addr; // 0 = empty slot, 1..512 = 1-based start address
    uint8_t profile;
    uint8_t role;
    uint8_t max_bri;
    uint8_t enabled;
    uint8_t reserved[2];
};

struct DmxConfig {
    uint8_t enabled;
    uint8_t sync_led;
    uint8_t blackout;
    uint8_t brightness;
    uint8_t strobe;
    uint8_t audio_strobe;
    uint8_t mh_mode;
    uint8_t mh_speed;
    uint8_t mh_range;
    uint8_t mh_pan;
    uint8_t mh_tilt;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t reserved[2];
    DmxFixture fixtures[kDmxMaxFixtures];
};

static_assert(sizeof(DmxFixture) == 8, "DmxFixture must be 8-byte POD");
static_assert(sizeof(DmxConfig) == 112, "DmxConfig must be 112-byte POD");

inline uint8_t dmxProfileChannels(DmxProfile p) {
    static constexpr uint8_t kCh[static_cast<size_t>(DmxProfile::Count)] = {
        1, 3, 4, 5, 4, 5, 6, 6, 7, 9, 11
    };
    const size_t idx = static_cast<size_t>(p);
    return (idx < static_cast<size_t>(DmxProfile::Count)) ? kCh[idx] : 1U;
}

inline const char* dmxProfileToStr(DmxProfile p) {
    switch (p) {
        case DmxProfile::Dim:     return "dim";
        case DmxProfile::Rgb:     return "rgb";
        case DmxProfile::Rgbw:    return "rgbw";
        case DmxProfile::Rgbwa:   return "rgbwa";
        case DmxProfile::Drgb:    return "drgb";
        case DmxProfile::Drgbw:   return "drgbw";
        case DmxProfile::Drgbwa:  return "drgbwa";
        case DmxProfile::Drgbws:  return "drgbws";
        case DmxProfile::Drgbwas: return "drgbwas";
        case DmxProfile::Mh9:     return "mh9";
        case DmxProfile::Mh11:    return "mh11";
        default:                  return "dim";
    }
}

inline bool parseDmxProfile(const char* tok, DmxProfile& out) {
    if (!tok || tok[0] == '\0') return false;
    if (tok[0] >= '0' && tok[0] <= '9') {
        if (tok[1] == '\0') {
            out = static_cast<DmxProfile>(tok[0] - '0');
            return true;
        }
        if (tok[0] == '1' && tok[1] == '0' && tok[2] == '\0') {
            out = DmxProfile::Mh11;
            return true;
        }
    }
    for (size_t i = 0; i < static_cast<size_t>(DmxProfile::Count); ++i) {
        const auto p = static_cast<DmxProfile>(i);
        if (ledStrEqIgnoreCase(tok, dmxProfileToStr(p))) {
            out = p;
            return true;
        }
    }
    return false;
}

inline const char* dmxRoleToStr(DmxRole r) {
    switch (r) {
        case DmxRole::All:     return "all";
        case DmxRole::Bass:    return "bass";
        case DmxRole::Mid:     return "mid";
        case DmxRole::High:    return "high";
        case DmxRole::Left:    return "left";
        case DmxRole::Right:   return "right";
        case DmxRole::Segment: return "segment";
        default:               return "all";
    }
}

inline bool parseDmxRole(const char* tok, DmxRole& out) {
    if (!tok || tok[0] == '\0') return false;
    if (tok[1] == '\0' && tok[0] >= '0' && tok[0] <= '6') {
        out = static_cast<DmxRole>(tok[0] - '0');
        return true;
    }
    if (ledStrEqIgnoreCase(tok, "seg")) {
        out = DmxRole::Segment;
        return true;
    }
    for (size_t i = 0; i < static_cast<size_t>(DmxRole::Count); ++i) {
        const auto r = static_cast<DmxRole>(i);
        if (ledStrEqIgnoreCase(tok, dmxRoleToStr(r))) {
            out = r;
            return true;
        }
    }
    return false;
}

inline const char* dmxMhModeToStr(DmxMhMode m) {
    switch (m) {
        case DmxMhMode::Static: return "static";
        case DmxMhMode::Sweep:  return "sweep";
        case DmxMhMode::Circle: return "circle";
        case DmxMhMode::Fig8:   return "fig8";
        case DmxMhMode::Beat:   return "beat";
        default:                return "sweep";
    }
}

inline bool parseDmxMhMode(const char* tok, DmxMhMode& out) {
    if (!tok || tok[0] == '\0') return false;
    if (tok[1] == '\0' && tok[0] >= '0' && tok[0] <= '4') {
        out = static_cast<DmxMhMode>(tok[0] - '0');
        return true;
    }
    for (size_t i = 0; i < static_cast<size_t>(DmxMhMode::Count); ++i) {
        const auto m = static_cast<DmxMhMode>(i);
        if (ledStrEqIgnoreCase(tok, dmxMhModeToStr(m))) {
            out = m;
            return true;
        }
    }
    return false;
}

inline DmxConfig defaultDmxConfig(uint8_t default_bri = 80) {
    DmxConfig cfg = {};
    cfg.enabled = 0U;
    cfg.sync_led = 1U;
    cfg.blackout = 0U;
    cfg.brightness = std::min<uint8_t>(default_bri, 100U);
    cfg.strobe = 0U;
    cfg.audio_strobe = 0U;
    cfg.mh_mode = static_cast<uint8_t>(DmxMhMode::Sweep);
    cfg.mh_speed = 45U;
    cfg.mh_range = 50U;
    cfg.mh_pan = 128U;
    cfg.mh_tilt = 128U;
    cfg.r = 0xE2U;
    cfg.g = 0xB8U;
    cfg.b = 0x57U;
    for (size_t i = 0; i < kDmxMaxFixtures; ++i) {
        cfg.fixtures[i].max_bri = 100U;
    }
    return cfg;
}

inline DmxFixture sanitizeDmxFixture(DmxFixture f) {
    if (f.addr > kDmxUniverseSize) f.addr = 0U;
    if (f.profile >= static_cast<uint8_t>(DmxProfile::Count)) f.profile = 0U;
    if (f.role >= static_cast<uint8_t>(DmxRole::Count)) f.role = 0U;
    if (f.max_bri > 100U) f.max_bri = 100U;
    f.enabled = (f.enabled != 0U) ? 1U : 0U;
    if (f.addr == 0U) f.enabled = 0U;
    f.reserved[0] = 0U;
    f.reserved[1] = 0U;
    return f;
}

inline DmxConfig sanitizeDmxConfig(DmxConfig cfg) {
    cfg.enabled = (cfg.enabled != 0U) ? 1U : 0U;
    cfg.sync_led = (cfg.sync_led != 0U) ? 1U : 0U;
    cfg.blackout = (cfg.blackout != 0U) ? 1U : 0U;
    if (cfg.brightness > 100U) cfg.brightness = 100U;
    if (cfg.strobe > 100U) cfg.strobe = 100U;
    cfg.audio_strobe = (cfg.audio_strobe != 0U) ? 1U : 0U;
    if (cfg.mh_mode >= static_cast<uint8_t>(DmxMhMode::Count)) {
        cfg.mh_mode = static_cast<uint8_t>(DmxMhMode::Sweep);
    }
    if (cfg.mh_speed > 100U) cfg.mh_speed = 100U;
    if (cfg.mh_range > 100U) cfg.mh_range = 100U;
    cfg.reserved[0] = 0U;
    cfg.reserved[1] = 0U;
    for (size_t i = 0; i < kDmxMaxFixtures; ++i) {
        cfg.fixtures[i] = sanitizeDmxFixture(cfg.fixtures[i]);
    }
    return cfg;
}

inline uint16_t dmxHighestFixtureChannel(const DmxConfig& cfg) {
    uint16_t max_ch = 0U;
    for (size_t i = 0; i < kDmxMaxFixtures; ++i) {
        const auto& f = cfg.fixtures[i];
        if (f.addr == 0U || f.enabled == 0U) continue;
        const uint16_t ch = dmxProfileChannels(static_cast<DmxProfile>(f.profile));
        const uint16_t end_ch = static_cast<uint16_t>(std::min<uint32_t>(kDmxUniverseSize, static_cast<uint32_t>(f.addr) + ch - 1U));
        if (end_ch > max_ch) max_ch = end_ch;
    }
    return max_ch;
}

inline void extractRgbwa(uint8_t r, uint8_t g, uint8_t b,
                         uint8_t& out_r, uint8_t& out_g, uint8_t& out_b,
                         uint8_t& out_w, uint8_t& out_a) {
    const uint8_t w = std::min({r, g, b});
    int rr = static_cast<int>(r) - static_cast<int>(w);
    int gg = static_cast<int>(g) - static_cast<int>(w);
    const int bb = static_cast<int>(b) - static_cast<int>(w);

    int a = 0;
    if (rr > 0 && gg > 0 && bb == 0) {
        a = std::min(rr, std::min(255, (gg * 3) / 2));
        rr -= a;
        gg = std::max(0, gg - (a * 2) / 3);
    }

    out_r = static_cast<uint8_t>(std::min(255, std::max(0, rr)));
    out_g = static_cast<uint8_t>(std::min(255, std::max(0, gg)));
    out_b = static_cast<uint8_t>(std::min(255, std::max(0, bb)));
    out_w = w;
    out_a = static_cast<uint8_t>(std::min(255, std::max(0, a)));
}

} // namespace a2dp_dsp
