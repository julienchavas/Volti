#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "led/led_types.h"

namespace a2dp_dsp {

// Gamma 2.2 LUT stored in Flash/RODATA (0 -> 0, 255 -> 255).
inline constexpr uint8_t kGamma22[256] = {
      0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   1,
      1,   1,   1,   1,   1,   1,   1,   1,   1,   2,   2,   2,   2,   2,   2,   2,
      3,   3,   3,   3,   3,   4,   4,   4,   4,   5,   5,   5,   5,   6,   6,   6,
      6,   7,   7,   7,   8,   8,   8,   9,   9,   9,  10,  10,  11,  11,  11,  12,
     12,  13,  13,  13,  14,  14,  15,  15,  16,  16,  17,  17,  18,  18,  19,  19,
     20,  20,  21,  22,  22,  23,  23,  24,  25,  25,  26,  26,  27,  28,  28,  29,
     30,  30,  31,  32,  33,  33,  34,  35,  36,  36,  37,  38,  39,  40,  40,  41,
     42,  43,  44,  45,  46,  46,  47,  48,  49,  50,  51,  52,  53,  54,  55,  56,
     57,  58,  59,  60,  61,  62,  63,  64,  65,  66,  67,  68,  69,  70,  71,  72,
     74,  75,  76,  77,  78,  79,  81,  82,  83,  84,  85,  87,  88,  89,  90,  92,
     93,  94,  96,  97,  98, 100, 101, 102, 104, 105, 106, 108, 109, 111, 112, 114,
    115, 116, 118, 119, 121, 122, 124, 125, 127, 128, 130, 131, 133, 135, 136, 138,
    139, 141, 143, 144, 146, 148, 149, 151, 153, 154, 156, 158, 159, 161, 163, 165,
    166, 168, 170, 172, 174, 175, 177, 179, 181, 183, 185, 187, 188, 190, 192, 194,
    196, 198, 200, 202, 204, 206, 208, 210, 212, 214, 216, 218, 220, 222, 224, 226,
    229, 231, 233, 235, 237, 239, 242, 244, 246, 248, 250, 253, 255, 255, 255, 255
};

inline uint8_t gammaCorrect(uint8_t v) {
    return kGamma22[v];
}

inline void hsvToRgb(uint16_t h_deg, uint8_t s, uint8_t v, uint8_t& r, uint8_t& g, uint8_t& b) {
    const uint16_t h = h_deg % 360U;
    const uint16_t sector = h / 60U;
    const uint16_t rem = h % 60U;
    const uint32_t max_v = v;
    const uint32_t min_v = (max_v * (255U - s)) / 255U;
    const uint32_t adj = ((max_v - min_v) * rem) / 60U;

    switch (sector) {
        case 0: r = static_cast<uint8_t>(max_v);       g = static_cast<uint8_t>(min_v + adj); b = static_cast<uint8_t>(min_v);       break;
        case 1: r = static_cast<uint8_t>(max_v - adj); g = static_cast<uint8_t>(max_v);       b = static_cast<uint8_t>(min_v);       break;
        case 2: r = static_cast<uint8_t>(min_v);       g = static_cast<uint8_t>(max_v);       b = static_cast<uint8_t>(min_v + adj); break;
        case 3: r = static_cast<uint8_t>(min_v);       g = static_cast<uint8_t>(max_v - adj); b = static_cast<uint8_t>(max_v);       break;
        case 4: r = static_cast<uint8_t>(min_v + adj); g = static_cast<uint8_t>(min_v);       b = static_cast<uint8_t>(max_v);       break;
        default:r = static_cast<uint8_t>(max_v);       g = static_cast<uint8_t>(min_v);       b = static_cast<uint8_t>(max_v - adj); break;
    }
}

inline void rgbToHueSat(uint8_t r, uint8_t g, uint8_t b, uint16_t& hue_deg, uint8_t& sat) {
    const uint8_t max_c = std::max({r, g, b});
    const uint8_t min_c = std::min({r, g, b});
    const int delta = static_cast<int>(max_c) - static_cast<int>(min_c);
    if (max_c == 0 || delta == 0) {
        hue_deg = 0U;
        sat = 0U;
        return;
    }
    sat = static_cast<uint8_t>((delta * 255) / max_c);
    int h = 0;
    if (max_c == r) {
        h = (60 * (static_cast<int>(g) - static_cast<int>(b))) / delta;
        if (h < 0) h += 360;
    } else if (max_c == g) {
        h = 120 + (60 * (static_cast<int>(b) - static_cast<int>(r))) / delta;
    } else {
        h = 240 + (60 * (static_cast<int>(r) - static_cast<int>(g))) / delta;
    }
    hue_deg = static_cast<uint16_t>((h + 360) % 360);
}

struct LedRenderContext {
    LedAudioMetrics audio;
    uint8_t active_source = 0; // 0=None, 1=BT, 2=Aux, 3=Mix
    bool bt_connected = false;
    bool muted = false;
    bool audio_flowing = false;
};

inline void batteryPctToRgb(uint8_t pct, uint8_t& r, uint8_t& g, uint8_t& b) {
    if (pct > 100U) {
        // Off / mains: soft cyan
        r = 56U;
        g = 189U;
        b = 248U;
        return;
    }
    uint16_t hue = 0U;
    if (pct <= 10U) {
        hue = 0U; // red
    } else if (pct <= 55U) {
        hue = static_cast<uint16_t>(((static_cast<uint32_t>(pct) - 10U) * 55U) / 45U); // red -> yellow
    } else if (pct <= 85U) {
        hue = static_cast<uint16_t>(55U + ((static_cast<uint32_t>(pct) - 55U) * 70U) / 30U); // yellow -> green
    } else {
        hue = 125U; // emerald green
    }
    hsvToRgb(hue, 245U, 255U, r, g, b);
}

class LedRenderer {
public:
    void triggerOverlay(uint8_t r, uint8_t g, uint8_t b, uint16_t duration_ms = 1100) {
        overlay_r_ = r;
        overlay_g_ = g;
        overlay_b_ = b;
        overlay_dur_ms_ = (duration_ms > 0U) ? duration_ms : 1U;
        overlay_ms_ = overlay_dur_ms_;
    }

    void triggerBatteryOverlay(uint8_t pct, uint8_t style = 0U, uint16_t duration_ms = 2500U) {
        bat_ov_pct_ = pct;
        bat_ov_style_ = (style <= 1U) ? style : 0U;
        bat_ov_dur_ms_ = std::max<uint16_t>(duration_ms, 500U);
        bat_ov_ms_ = bat_ov_dur_ms_;
    }

    bool hasActiveOverlay() const {
        return overlay_ms_ > 0U;
    }

    bool hasActiveBatteryOverlay() const {
        return bat_ov_ms_ > 0U;
    }

    size_t renderFrame(const LedConfig& raw_cfg,
                       const LedRenderContext& ctx,
                       uint32_t dt_ms,
                       uint8_t* out_grb,
                       size_t max_leds) {
        if (!out_grb || max_leds == 0U) return 0U;
        const LedConfig cfg = sanitizeLedConfig(raw_cfg, static_cast<uint8_t>(std::min<size_t>(max_leds, 255U)));
        const size_t n = std::min<size_t>(cfg.count, max_leds);
        const size_t tx_n = std::max(n, static_cast<size_t>(std::min<size_t>(last_count_, max_leds)));
        last_count_ = static_cast<uint8_t>(n);

        const float dt = std::min(static_cast<float>(dt_ms) * 0.001f, 0.25f);
        const float rate = 0.25f + (static_cast<float>(cfg.speed) * 0.01f) * 2.25f;
        phase_ += dt * rate;
        if (phase_ >= 1000.0f) phase_ -= 1000.0f;

        if (overlay_ms_ > 0U) {
            overlay_ms_ = (dt_ms >= overlay_ms_) ? 0U : static_cast<uint16_t>(overlay_ms_ - dt_ms);
        }

        if (bat_ov_ms_ > 0U) {
            bat_ov_ms_ = (dt_ms >= bat_ov_ms_) ? 0U : static_cast<uint16_t>(bat_ov_ms_ - dt_ms);
            if (bat_ov_ms_ > 0U) {
                const uint32_t elapsed_ms = static_cast<uint32_t>(bat_ov_dur_ms_ - bat_ov_ms_);
                const uint8_t eff_bri = std::max<uint8_t>(cfg.brightness, 35U);
                float env = 1.0f;
                if (elapsed_ms < 200U) {
                    env = static_cast<float>(elapsed_ms) / 200.0f;
                } else if (bat_ov_ms_ < 400U) {
                    env = static_cast<float>(bat_ov_ms_) / 400.0f;
                }
                const float pulse = (bat_ov_pct_ <= 15U)
                    ? (0.45f + 0.55f * (0.5f + 0.5f * std::sin(static_cast<float>(elapsed_ms) * 0.014f)))
                    : 1.0f;

                uint8_t br = 0, bg = 0, bb = 0;
                batteryPctToRgb(bat_ov_pct_, br, bg, bb);

                auto writeBatPixel = [&](size_t idx, uint8_t r, uint8_t g, uint8_t b, float f) {
                    const uint32_t scale = static_cast<uint32_t>(eff_bri);
                    const float fr = std::clamp(static_cast<float>(r) * f, 0.0f, 255.0f);
                    const float fg = std::clamp(static_cast<float>(g) * f, 0.0f, 255.0f);
                    const float fb = std::clamp(static_cast<float>(b) * f, 0.0f, 255.0f);
                    const uint8_t sr = gammaCorrect(static_cast<uint8_t>((static_cast<uint32_t>(fr) * scale + 50U) / 100U));
                    const uint8_t sg = gammaCorrect(static_cast<uint8_t>((static_cast<uint32_t>(fg) * scale + 50U) / 100U));
                    const uint8_t sb = gammaCorrect(static_cast<uint8_t>((static_cast<uint32_t>(fb) * scale + 50U) / 100U));
                    out_grb[idx * 3U + 0U] = sg;
                    out_grb[idx * 3U + 1U] = sr;
                    out_grb[idx * 3U + 2U] = sb;
                };

                if (bat_ov_style_ == 1U || bat_ov_pct_ > 100U) {
                    const float breath = (bat_ov_pct_ > 100U)
                        ? (0.65f + 0.35f * (0.5f + 0.5f * std::sin(static_cast<float>(elapsed_ms) * 0.005f)))
                        : 1.0f;
                    const float factor = env * pulse * breath;
                    for (size_t i = 0; i < n; ++i) {
                        writeBatPixel(i, br, bg, bb, factor);
                    }
                } else {
                    const float sweep = std::min(1.0f, static_cast<float>(elapsed_ms) / 300.0f);
                    const float ease_sweep = 1.0f - (1.0f - sweep) * (1.0f - sweep);
                    const float target_leds = std::max(1.0f, (static_cast<float>(bat_ov_pct_) * 0.01f) * static_cast<float>(n)) * ease_sweep;
                    for (size_t i = 0; i < n; ++i) {
                        const float cov = std::clamp(target_leds - static_cast<float>(i), 0.0f, 1.0f);
                        if (cov > 0.0f) {
                            writeBatPixel(i, br, bg, bb, cov * env * pulse);
                        } else if (n >= 4U) {
                            writeBatPixel(i, 14U, 14U, 16U, env);
                        } else {
                            out_grb[i * 3U + 0U] = 0U;
                            out_grb[i * 3U + 1U] = 0U;
                            out_grb[i * 3U + 2U] = 0U;
                        }
                    }
                }
                if (tx_n > n) {
                    std::memset(out_grb + n * 3U, 0, (tx_n - n) * 3U);
                }
                return tx_n;
            }
        }

        const LedMode mode = static_cast<LedMode>(cfg.mode);
        if (mode == LedMode::Off || cfg.brightness == 0U) {
            std::memset(out_grb, 0, tx_n * 3U);
            return tx_n;
        }

        const float sens = 0.4f + (static_cast<float>(cfg.sensitivity) * 0.01f) * 2.1f;
        const float raw_bass = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.bass / 255.0f) * sens) : 0.0f;
        const float raw_mid  = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.mid  / 255.0f) * sens) : 0.0f;
        const float raw_high = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.high / 255.0f) * sens) : 0.0f;
        const float raw_l    = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.peak_l / 255.0f) * sens) : 0.0f;
        const float raw_r    = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.peak_r / 255.0f) * sens) : 0.0f;
        const float raw_pk   = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.peak / 255.0f) * sens) : 0.0f;

        auto smoothEnv = [&](float cur, float target, float att_tau, float rel_tau) {
            const float tau = (target > cur) ? att_tau : rel_tau;
            const float a = 1.0f - std::exp(-dt / std::max(tau, 0.005f));
            return cur + a * (target - cur);
        };

        bass_  = smoothEnv(bass_,  raw_bass, 0.015f, 0.14f);
        mid_   = smoothEnv(mid_,   raw_mid,  0.020f, 0.16f);
        high_  = smoothEnv(high_,  raw_high, 0.012f, 0.12f);
        lvl_l_ = smoothEnv(lvl_l_, raw_l,    0.015f, 0.16f);
        lvl_r_ = smoothEnv(lvl_r_, raw_r,    0.015f, 0.16f);

        if (lvl_l_ >= hold_l_) hold_l_ = lvl_l_;
        else hold_l_ = std::max(0.0f, hold_l_ - dt * 0.45f);
        if (lvl_r_ >= hold_r_) hold_r_ = lvl_r_;
        else hold_r_ = std::max(0.0f, hold_r_ - dt * 0.45f);

        auto writePixel = [&](size_t idx, uint8_t r, uint8_t g, uint8_t b) {
            if (cfg.status_overlay != 0U && overlay_ms_ > 0U && overlay_dur_ms_ > 0U) {
                const float alpha = static_cast<float>(overlay_ms_) / static_cast<float>(overlay_dur_ms_);
                r = static_cast<uint8_t>(r * (1.0f - alpha) + overlay_r_ * alpha);
                g = static_cast<uint8_t>(g * (1.0f - alpha) + overlay_g_ * alpha);
                b = static_cast<uint8_t>(b * (1.0f - alpha) + overlay_b_ * alpha);
            }
            const uint32_t scale = static_cast<uint32_t>(cfg.brightness);
            const uint8_t sr = gammaCorrect(static_cast<uint8_t>((static_cast<uint32_t>(r) * scale + 50U) / 100U));
            const uint8_t sg = gammaCorrect(static_cast<uint8_t>((static_cast<uint32_t>(g) * scale + 50U) / 100U));
            const uint8_t sb = gammaCorrect(static_cast<uint8_t>((static_cast<uint32_t>(b) * scale + 50U) / 100U));
            // WS2812B wire order is GRB
            out_grb[idx * 3U + 0U] = sg;
            out_grb[idx * 3U + 1U] = sr;
            out_grb[idx * 3U + 2U] = sb;
        };

        auto fillSolid = [&](uint8_t r, uint8_t g, uint8_t b, float mul) {
            const uint8_t mr = static_cast<uint8_t>(std::min(255.0f, r * mul));
            const uint8_t mg = static_cast<uint8_t>(std::min(255.0f, g * mul));
            const uint8_t mb = static_cast<uint8_t>(std::min(255.0f, b * mul));
            for (size_t i = 0; i < n; ++i) writePixel(i, mr, mg, mb);
        };

        const float wave = 0.5f - 0.5f * std::cos(phase_ * 6.2831853f);

        switch (mode) {
            case LedMode::Status: {
                if (ctx.muted) {
                    fillSolid(0xEF, 0x44, 0x44, 0.25f + 0.75f * wave);
                } else if (ctx.active_source == 3U) {
                    fillSolid(0xA8, 0x55, 0xF7, 0.85f);
                } else if (ctx.active_source == 2U) {
                    fillSolid(0x10, 0xB9, 0x81, 0.85f);
                } else if (ctx.active_source == 1U) {
                    fillSolid(0xE2, 0xB8, 0x57, 0.90f);
                } else if (ctx.bt_connected) {
                    fillSolid(0xE2, 0xB8, 0x57, 0.35f + 0.20f * wave);
                } else {
                    fillSolid(0x38, 0xBD, 0xF8, 0.20f + 0.65f * wave);
                }
                break;
            }

            case LedMode::Solid: {
                fillSolid(cfg.r, cfg.g, cfg.b, 1.0f);
                break;
            }

            case LedMode::Breath: {
                fillSolid(cfg.r, cfg.g, cfg.b, 0.18f + 0.82f * wave);
                break;
            }

            case LedMode::Pulse: {
                const float center = (n > 1U) ? (static_cast<float>(n - 1U) * 0.5f) : 0.0f;
                const float inv_half = (center > 0.5f) ? (1.0f / center) : 1.0f;
                const float reach = 0.15f + 0.95f * bass_;
                for (size_t i = 0; i < n; ++i) {
                    const float dist = std::fabs(static_cast<float>(i) - center) * inv_half;
                    float energy = 0.10f;
                    if (dist <= reach) {
                        const float falloff = 1.0f - (dist / std::max(reach, 0.05f));
                        energy = std::min(1.0f, 0.12f + bass_ * (0.4f + 0.9f * falloff));
                    }
                    const float flash = (bass_ > 0.72f && dist < 0.35f) ? (bass_ - 0.72f) * 2.2f : 0.0f;
                    const uint8_t pr = static_cast<uint8_t>(std::min(255.0f, cfg.r * energy + 255.0f * flash));
                    const uint8_t pg = static_cast<uint8_t>(std::min(255.0f, cfg.g * energy + 235.0f * flash));
                    const uint8_t pb = static_cast<uint8_t>(std::min(255.0f, cfg.b * energy + 190.0f * flash));
                    writePixel(i, pr, pg, pb);
                }
                break;
            }

            case LedMode::Vu: {
                if (n == 1U) {
                    const float lvl = std::max(lvl_l_, lvl_r_);
                    const bool hot = (lvl > 0.82f) || (ctx.audio.limiting > 40U);
                    const uint8_t vr = hot ? 255U : static_cast<uint8_t>(cfg.r * lvl);
                    const uint8_t vg = hot ? 50U  : static_cast<uint8_t>(cfg.g * lvl);
                    const uint8_t vb = hot ? 40U  : static_cast<uint8_t>(cfg.b * lvl);
                    writePixel(0, vr, vg, vb);
                } else {
                    const size_t half = n / 2U;
                    const size_t odd = n & 1U;
                    auto renderSide = [&](size_t idx, size_t step, size_t span, float lvl, float hold) {
                        const float pos = (static_cast<float>(step) + 0.5f) / static_cast<float>(std::max<size_t>(span, 1U));
                        const float prev_pos = static_cast<float>(step) / static_cast<float>(std::max<size_t>(span, 1U));
                        const bool is_hold = (hold > 0.05f) && (hold >= prev_pos && hold < pos + (0.6f / static_cast<float>(span)));
                        float intensity = 0.0f;
                        if (lvl >= pos) {
                            intensity = 1.0f;
                        } else if (lvl > prev_pos) {
                            intensity = (lvl - prev_pos) * static_cast<float>(span);
                        } else if (is_hold) {
                            intensity = 0.85f;
                        }
                        if (intensity <= 0.01f) {
                            writePixel(idx, 0, 0, 0);
                            return;
                        }
                        const bool clip_zone = (pos > 0.82f) || (ctx.audio.limiting > 40U && intensity > 0.5f);
                        const uint8_t br = clip_zone ? 239U : cfg.r;
                        const uint8_t bg = clip_zone ? 68U  : cfg.g;
                        const uint8_t bb = clip_zone ? 68U  : cfg.b;
                        writePixel(idx,
                                   static_cast<uint8_t>(br * intensity),
                                   static_cast<uint8_t>(bg * intensity),
                                   static_cast<uint8_t>(bb * intensity));
                    };
                    for (size_t s = 0; s < half; ++s) {
                        renderSide(half - 1U - s, s, half, lvl_l_, hold_l_);
                        renderSide(half + odd + s, s, half, lvl_r_, hold_r_);
                    }
                    if (odd) {
                        const float mono = 0.5f * (lvl_l_ + lvl_r_);
                        const float m = std::max(0.08f, mono);
                        writePixel(half,
                                   static_cast<uint8_t>(cfg.r * m),
                                   static_cast<uint8_t>(cfg.g * m),
                                   static_cast<uint8_t>(cfg.b * m));
                    }
                }
                break;
            }

            case LedMode::Spectrum: {
                uint16_t base_h = 40U;
                uint8_t base_s = 200U;
                rgbToHueSat(cfg.r, cfg.g, cfg.b, base_h, base_s);
                if (base_s < 40U) base_s = 180U;
                uint8_t mid_r = 0, mid_g = 0, mid_b = 0;
                hsvToRgb(static_cast<uint16_t>((base_h + 75U) % 360U), base_s, 255U, mid_r, mid_g, mid_b);
                const float center = (n > 1U) ? (static_cast<float>(n - 1U) * 0.5f) : 0.0f;
                const float inv_half = (center > 0.5f) ? (1.0f / center) : 1.0f;
                for (size_t i = 0; i < n; ++i) {
                    const float d = std::fabs(static_cast<float>(i) - center) * inv_half;
                    const float w_bass = std::max(0.0f, 1.0f - d * 1.8f);
                    const float w_mid  = std::max(0.0f, 1.0f - std::fabs(d - 0.5f) * 2.2f);
                    const float w_high = std::max(0.0f, (d - 0.45f) * 1.8f);
                    const float e_bass = 0.12f + bass_ * 0.95f;
                    const float e_mid  = 0.08f + mid_ * 0.95f;
                    const float e_high = 0.04f + high_ * 1.10f;
                    const float r = cfg.r * w_bass * e_bass + mid_r * w_mid * e_mid + 120.0f * w_high * e_high;
                    const float g = cfg.g * w_bass * e_bass + mid_g * w_mid * e_mid + 210.0f * w_high * e_high;
                    const float b = cfg.b * w_bass * e_bass + mid_b * w_mid * e_mid + 255.0f * w_high * e_high;
                    writePixel(i,
                               static_cast<uint8_t>(std::min(255.0f, r)),
                               static_cast<uint8_t>(std::min(255.0f, g)),
                               static_cast<uint8_t>(std::min(255.0f, b)));
                }
                break;
            }

            case LedMode::Rainbow: {
                const uint16_t base_hue = static_cast<uint16_t>(phase_ * 120.0f) % 360U;
                const float audio_boost = ctx.audio_flowing ? (0.65f + 0.35f * raw_pk) : 0.85f;
                const uint8_t val = static_cast<uint8_t>(std::min(255.0f, 255.0f * audio_boost));
                for (size_t i = 0; i < n; ++i) {
                    const uint16_t h = static_cast<uint16_t>((base_hue + (i * 360U) / std::max<size_t>(n, 1U)) % 360U);
                    uint8_t rr = 0, gg = 0, bb = 0;
                    hsvToRgb(h, 240U, val, rr, gg, bb);
                    writePixel(i, rr, gg, bb);
                }
                break;
            }

            default:
                fillSolid(cfg.r, cfg.g, cfg.b, 1.0f);
                break;
        }

        if (tx_n > n) {
            std::memset(out_grb + n * 3U, 0, (tx_n - n) * 3U);
        }
        return tx_n;
    }

private:
    float bass_ = 0.0f;
    float mid_ = 0.0f;
    float high_ = 0.0f;
    float lvl_l_ = 0.0f;
    float lvl_r_ = 0.0f;
    float hold_l_ = 0.0f;
    float hold_r_ = 0.0f;
    float phase_ = 0.0f;
    uint16_t overlay_ms_ = 0U;
    uint16_t overlay_dur_ms_ = 0U;
    uint8_t overlay_r_ = 0U;
    uint8_t overlay_g_ = 0U;
    uint8_t overlay_b_ = 0U;
    uint16_t bat_ov_ms_ = 0U;
    uint16_t bat_ov_dur_ms_ = 0U;
    uint8_t bat_ov_pct_ = 255U;
    uint8_t bat_ov_style_ = 0U;
    uint8_t last_count_ = 0U;
};

} // namespace a2dp_dsp
