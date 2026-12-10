#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace a2dp_dsp {

enum class LedMode : uint8_t {
    Off      = 0,
    Status   = 1,
    Solid    = 2,
    Breath   = 3,
    Pulse    = 4,
    Vu       = 5,
    Spectrum = 6,
    Rainbow  = 7,
    Count    = 8
};

struct LedConfig {
    uint8_t mode;
    uint8_t brightness;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t speed;
    uint8_t sensitivity;
    uint8_t count;
    uint8_t status_overlay;
    uint8_t reserved[3];
};

static_assert(sizeof(LedConfig) == 12, "LedConfig must stay 12-byte POD for NVS");

struct LedAudioMetrics {
    uint8_t bass = 0;
    uint8_t mid = 0;
    uint8_t high = 0;
    uint8_t peak = 0;
    uint8_t peak_l = 0;
    uint8_t peak_r = 0;
    uint8_t limiting = 0;
    uint8_t seq = 0;
};

inline LedConfig defaultLedConfig(uint8_t default_count = 24, uint8_t default_bri = 30) {
    LedConfig cfg = {};
    cfg.mode = static_cast<uint8_t>(LedMode::Status);
    cfg.brightness = std::min<uint8_t>(default_bri, 100);
    cfg.r = 0xE2U;
    cfg.g = 0xB8U;
    cfg.b = 0x57U; // Volti gold #E2B857
    cfg.speed = 50U;
    cfg.sensitivity = 60U;
    cfg.count = std::max<uint8_t>(1, default_count);
    cfg.status_overlay = 1U;
    return cfg;
}

inline LedConfig sanitizeLedConfig(LedConfig cfg, uint8_t max_count = 120) {
    if (cfg.mode >= static_cast<uint8_t>(LedMode::Count)) {
        cfg.mode = static_cast<uint8_t>(LedMode::Status);
    }
    if (cfg.brightness > 100U) cfg.brightness = 100U;
    if (cfg.speed > 100U) cfg.speed = 100U;
    if (cfg.sensitivity > 100U) cfg.sensitivity = 100U;
    const uint8_t max_c = (max_count >= 1U) ? max_count : 1U;
    if (cfg.count < 1U) cfg.count = 1U;
    if (cfg.count > max_c) cfg.count = max_c;
    cfg.status_overlay = (cfg.status_overlay != 0U) ? 1U : 0U;
    cfg.reserved[0] = 0U;
    cfg.reserved[1] = 0U;
    cfg.reserved[2] = 0U;
    return cfg;
}

inline const char* ledModeToStr(LedMode m) {
    switch (m) {
        case LedMode::Off:      return "off";
        case LedMode::Status:   return "status";
        case LedMode::Solid:    return "solid";
        case LedMode::Breath:   return "breath";
        case LedMode::Pulse:    return "pulse";
        case LedMode::Vu:       return "vu";
        case LedMode::Spectrum: return "spectrum";
        case LedMode::Rainbow:  return "rainbow";
        default:                return "status";
    }
}

inline bool ledStrEqIgnoreCase(const char* a, const char* b) {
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

inline bool parseLedMode(const char* tok, LedMode& out) {
    if (!tok || tok[0] == '\0') return false;
    if (tok[1] == '\0' && tok[0] >= '0' && tok[0] <= '7') {
        out = static_cast<LedMode>(tok[0] - '0');
        return true;
    }
    if (ledStrEqIgnoreCase(tok, "off"))      { out = LedMode::Off; return true; }
    if (ledStrEqIgnoreCase(tok, "status"))   { out = LedMode::Status; return true; }
    if (ledStrEqIgnoreCase(tok, "solid"))    { out = LedMode::Solid; return true; }
    if (ledStrEqIgnoreCase(tok, "breath"))   { out = LedMode::Breath; return true; }
    if (ledStrEqIgnoreCase(tok, "pulse") ||
        ledStrEqIgnoreCase(tok, "music"))    { out = LedMode::Pulse; return true; }
    if (ledStrEqIgnoreCase(tok, "vu"))       { out = LedMode::Vu; return true; }
    if (ledStrEqIgnoreCase(tok, "spectrum")) { out = LedMode::Spectrum; return true; }
    if (ledStrEqIgnoreCase(tok, "rainbow"))  { out = LedMode::Rainbow; return true; }
    return false;
}

inline int ledHexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

inline bool parseHexColor(const char* tok, uint8_t& r, uint8_t& g, uint8_t& b) {
    if (!tok) return false;
    if (tok[0] == '#') ++tok;
    if (std::strlen(tok) != 6) return false;
    int nibbles[6];
    for (int i = 0; i < 6; ++i) {
        nibbles[i] = ledHexNibble(tok[i]);
        if (nibbles[i] < 0) return false;
    }
    r = static_cast<uint8_t>((nibbles[0] << 4) | nibbles[1]);
    g = static_cast<uint8_t>((nibbles[2] << 4) | nibbles[3]);
    b = static_cast<uint8_t>((nibbles[4] << 4) | nibbles[5]);
    return true;
}

} // namespace a2dp_dsp
