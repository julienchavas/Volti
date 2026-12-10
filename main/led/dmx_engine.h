#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "led/dmx_types.h"
#include "led/led_effects.h"

namespace a2dp_dsp {

class DmxEngine {
public:
    static constexpr size_t kMaxOverrides = 16U;

    bool setOverride(uint16_t ch, uint8_t val) {
        if (ch < 1U || ch > kDmxUniverseSize) return false;
        for (size_t i = 0; i < kMaxOverrides; ++i) {
            if (overrides_[i].active && overrides_[i].ch == ch) {
                overrides_[i].val = val;
                return true;
            }
        }
        for (size_t i = 0; i < kMaxOverrides; ++i) {
            if (!overrides_[i].active) {
                overrides_[i].ch = ch;
                overrides_[i].val = val;
                overrides_[i].active = 1U;
                return true;
            }
        }
        return false;
    }

    void clearOverrides() {
        std::memset(overrides_, 0, sizeof(overrides_));
    }

    uint16_t highestOverrideChannel() const {
        uint16_t max_ch = 0U;
        for (size_t i = 0; i < kMaxOverrides; ++i) {
            if (overrides_[i].active && overrides_[i].ch > max_ch) {
                max_ch = overrides_[i].ch;
            }
        }
        return max_ch;
    }

    void triggerFlash(uint16_t duration_ms, bool hold) {
        if (hold) {
            flash_hold_ = true;
            flash_ms_ = 5000U; // safety timeout
        } else {
            flash_hold_ = false;
            flash_ms_ = std::min<uint16_t>(3000U, std::max<uint16_t>(50U, duration_ms));
        }
    }

    void stopFlash() {
        flash_hold_ = false;
        flash_ms_ = 0U;
    }

    bool isFlashActive() const {
        return flash_ms_ > 0U;
    }

    uint16_t renderUniverse(const DmxConfig& raw_cfg,
                            const LedConfig& raw_led_cfg,
                            const LedRenderContext& ctx,
                            const uint8_t* led_grb,
                            size_t led_count,
                            uint32_t dt_ms,
                            uint8_t out_slots[kDmxUniverseSize + 1]) {
        std::memset(out_slots, 0, kDmxUniverseSize + 1U);
        const DmxConfig cfg = sanitizeDmxConfig(raw_cfg);
        const LedConfig led_cfg = sanitizeLedConfig(raw_led_cfg);

        const uint16_t highest_ch = std::max(dmxHighestFixtureChannel(cfg), highestOverrideChannel());
        const uint16_t tx_slots = static_cast<uint16_t>(
            std::min<uint32_t>(kDmxUniverseSize, std::max<uint32_t>(24U, highest_ch)));

        if (flash_ms_ > 0U) {
            flash_ms_ = (dt_ms >= flash_ms_) ? 0U : static_cast<uint16_t>(flash_ms_ - dt_ms);
            if (flash_ms_ == 0U) flash_hold_ = false;
        }

        if (cfg.blackout != 0U) {
            flash_ms_ = 0U;
            flash_hold_ = false;
            astrobe_flash_ms_ = 0U;
            return tx_slots;
        }

        const float dt = std::min(static_cast<float>(dt_ms) * 0.001f, 0.25f);
        const float sens = 0.4f + (static_cast<float>(led_cfg.sensitivity) * 0.01f) * 2.1f;

        const float raw_bass = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.bass / 255.0f) * sens) : 0.0f;
        const float raw_mid  = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.mid  / 255.0f) * sens) : 0.0f;
        const float raw_high = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.high / 255.0f) * sens) : 0.0f;
        const float raw_l    = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.peak_l / 255.0f) * sens) : 0.0f;
        const float raw_r    = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.peak_r / 255.0f) * sens) : 0.0f;
        const float raw_pk   = ctx.audio_flowing ? std::min(1.0f, (ctx.audio.peak / 255.0f) * sens) : 0.0f;

        auto smooth = [&](float cur, float target, float att_tau, float rel_tau) {
            const float tau = (target > cur) ? att_tau : rel_tau;
            const float a = 1.0f - std::exp(-dt / std::max(tau, 0.005f));
            return cur + a * (target - cur);
        };

        bass_      = smooth(bass_,      raw_bass, 0.015f, 0.14f);
        mid_       = smooth(mid_,       raw_mid,  0.020f, 0.16f);
        high_      = smooth(high_,      raw_high, 0.012f, 0.12f);
        lvl_l_     = smooth(lvl_l_,     raw_l,    0.015f, 0.16f);
        lvl_r_     = smooth(lvl_r_,     raw_r,    0.015f, 0.16f);
        bass_slow_ = smooth(bass_slow_, raw_bass, 0.25f,  0.45f);

        if (beat_cooldown_ms_ > 0U) {
            beat_cooldown_ms_ = (dt_ms >= beat_cooldown_ms_) ? 0U : static_cast<uint16_t>(beat_cooldown_ms_ - dt_ms);
        }
        if (astrobe_flash_ms_ > 0U) {
            astrobe_flash_ms_ = (dt_ms >= astrobe_flash_ms_) ? 0U : static_cast<uint16_t>(astrobe_flash_ms_ - dt_ms);
        }

        bool beat_hit = false;
        if (ctx.audio_flowing && raw_bass > 0.32f &&
            raw_bass > (bass_slow_ * 1.38f + 0.08f) && beat_cooldown_ms_ == 0U) {
            beat_hit = true;
            beat_cooldown_ms_ = 160U;
            if (cfg.audio_strobe != 0U) {
                astrobe_flash_ms_ = 75U;
            }
        }

        // Software strobe gate for fixtures without dedicated strobe channel
        bool sw_strobe_on = true;
        if (cfg.strobe > 0U) {
            const uint32_t period_ms = std::max<uint32_t>(55U, 500U - (static_cast<uint32_t>(cfg.strobe) * 445U) / 100U);
            strobe_acc_ms_ = (strobe_acc_ms_ + dt_ms) % period_ms;
            sw_strobe_on = (strobe_acc_ms_ < (period_ms * 35U) / 100U);
        } else {
            strobe_acc_ms_ = 0U;
        }

        // Moving Head kinematics (16-bit Pan/Tilt)
        const float mh_rate = 0.15f + (static_cast<float>(cfg.mh_speed) * 0.01f) * 1.35f;
        mh_phase_ += dt * mh_rate;
        if (mh_phase_ >= 1000.0f) mh_phase_ -= 1000.0f;

        const float led_rate = 0.25f + (static_cast<float>(led_cfg.speed) * 0.01f) * 2.25f;
        led_phase_ += dt * led_rate;
        if (led_phase_ >= 1000.0f) led_phase_ -= 1000.0f;

        const float center_pan = static_cast<float>(cfg.mh_pan) / 255.0f;
        const float center_tilt = static_cast<float>(cfg.mh_tilt) / 255.0f;
        const float amp = (static_cast<float>(cfg.mh_range) * 0.01f) * 0.5f;
        const float ang = mh_phase_ * 6.2831853f;

        float pan_norm = center_pan;
        float tilt_norm = center_tilt;
        switch (static_cast<DmxMhMode>(cfg.mh_mode)) {
            case DmxMhMode::Static:
                break;
            case DmxMhMode::Sweep:
                pan_norm = center_pan + amp * std::sin(ang);
                break;
            case DmxMhMode::Circle:
                pan_norm = center_pan + amp * std::cos(ang);
                tilt_norm = center_tilt + amp * 0.65f * std::sin(ang);
                break;
            case DmxMhMode::Fig8:
                pan_norm = center_pan + amp * std::sin(ang);
                tilt_norm = center_tilt + amp * 0.65f * std::sin(ang * 2.0f);
                break;
            case DmxMhMode::Beat:
                if (beat_hit) {
                    mh_prng_ = mh_prng_ * 1664525U + 1013904223U;
                    const float rx = (static_cast<float>((mh_prng_ >> 16) & 0xFFU) / 127.5f) - 1.0f;
                    const float ry = (static_cast<float>((mh_prng_ >> 8) & 0xFFU) / 127.5f) - 1.0f;
                    mh_target_pan_ = std::min(1.0f, std::max(0.0f, center_pan + amp * rx));
                    mh_target_tilt_ = std::min(1.0f, std::max(0.0f, center_tilt + amp * 0.7f * ry));
                }
                {
                    const float slew = 1.0f - std::exp(-dt * (2.5f + mh_rate * 4.0f));
                    mh_cur_pan_ += slew * (mh_target_pan_ - mh_cur_pan_);
                    mh_cur_tilt_ += slew * (mh_target_tilt_ - mh_cur_tilt_);
                }
                pan_norm = mh_cur_pan_;
                tilt_norm = mh_cur_tilt_;
                break;
            default:
                break;
        }
        pan_norm = std::min(1.0f, std::max(0.0f, pan_norm));
        tilt_norm = std::min(1.0f, std::max(0.0f, tilt_norm));
        const uint16_t pan16 = static_cast<uint16_t>(pan_norm * 65535.0f + 0.5f);
        const uint16_t tilt16 = static_cast<uint16_t>(tilt_norm * 65535.0f + 0.5f);
        const uint8_t mh_speed_dmx = static_cast<uint8_t>(255U - (static_cast<uint32_t>(cfg.mh_speed) * 255U) / 100U);

        // Count active Segment fixtures for even distribution across the WS2812B strip
        size_t seg_total = 0U;
        for (size_t i = 0; i < kDmxMaxFixtures; ++i) {
            const auto& f = cfg.fixtures[i];
            if (f.addr != 0U && f.enabled != 0U && f.role == static_cast<uint8_t>(DmxRole::Segment)) {
                ++seg_total;
            }
        }

        const bool flash_active = (flash_ms_ > 0U);
        const bool astrobe_active = (astrobe_flash_ms_ > 0U);
        const uint8_t hw_strobe_dmx = astrobe_active ? 235U
            : ((cfg.strobe > 0U) ? static_cast<uint8_t>(16U + (static_cast<uint32_t>(cfg.strobe) * 229U) / 100U) : 0U);

        size_t seg_idx = 0U;
        for (size_t i = 0; i < kDmxMaxFixtures; ++i) {
            const auto& f = cfg.fixtures[i];
            if (f.addr == 0U || f.enabled == 0U) continue;

            uint8_t cr = cfg.r, cg = cfg.g, cb = cfg.b;
            float dim_mul = 1.0f;

            if (flash_active) {
                cr = 255U; cg = 255U; cb = 255U;
                dim_mul = 1.0f;
            } else if (astrobe_active) {
                cr = 255U; cg = 240U; cb = 210U;
                dim_mul = 1.0f;
            } else if (cfg.sync_led != 0U) {
                const LedMode lm = static_cast<LedMode>(led_cfg.mode);
                if (lm == LedMode::Off) {
                    dim_mul = 0.0f;
                } else if (f.role == static_cast<uint8_t>(DmxRole::Segment) && led_grb && led_count > 0U) {
                    const size_t px = (seg_total > 1U) ? ((seg_idx * (led_count - 1U)) / (seg_total - 1U)) : 0U;
                    // Normalize gamma/brightness back up roughly so DMX master dimmer works independently
                    const float inv_bri = (led_cfg.brightness > 5U) ? (100.0f / static_cast<float>(led_cfg.brightness)) : 1.0f;
                    const float lg = std::sqrt(static_cast<float>(led_grb[px * 3U + 0U]) / 255.0f) * inv_bri;
                    const float lr = std::sqrt(static_cast<float>(led_grb[px * 3U + 1U]) / 255.0f) * inv_bri;
                    const float lb = std::sqrt(static_cast<float>(led_grb[px * 3U + 2U]) / 255.0f) * inv_bri;
                    cr = static_cast<uint8_t>(std::min(255.0f, lr * 255.0f));
                    cg = static_cast<uint8_t>(std::min(255.0f, lg * 255.0f));
                    cb = static_cast<uint8_t>(std::min(255.0f, lb * 255.0f));
                    dim_mul = 1.0f;
                    ++seg_idx;
                } else {
                    // Base color from LED mode
                    cr = led_cfg.r; cg = led_cfg.g; cb = led_cfg.b;
                    const float wave = 0.5f - 0.5f * std::cos(led_phase_ * 6.2831853f);
                    if (lm == LedMode::Status) {
                        if (ctx.muted) { cr = 0xEF; cg = 0x44; cb = 0x44; dim_mul = 0.35f + 0.65f * wave; }
                        else if (ctx.active_source == 3U) { cr = 0xA8; cg = 0x55; cb = 0xF7; dim_mul = 0.85f; }
                        else if (ctx.active_source == 2U) { cr = 0x10; cg = 0xB9; cb = 0x81; dim_mul = 0.85f; }
                        else if (ctx.active_source == 1U) { cr = 0xE2; cg = 0xB8; cb = 0x57; dim_mul = 0.90f; }
                        else if (ctx.bt_connected)        { cr = 0xE2; cg = 0xB8; cb = 0x57; dim_mul = 0.40f + 0.20f * wave; }
                        else                              { cr = 0x38; cg = 0xBD; cb = 0xF8; dim_mul = 0.25f + 0.65f * wave; }
                    } else if (lm == LedMode::Breath) {
                        dim_mul = 0.18f + 0.82f * wave;
                    } else if (lm == LedMode::Rainbow) {
                        const uint16_t h = static_cast<uint16_t>(static_cast<uint32_t>(led_phase_ * 120.0f) + i * 30U) % 360U;
                        hsvToRgb(h, 240U, 255U, cr, cg, cb);
                        dim_mul = ctx.audio_flowing ? (0.65f + 0.35f * raw_pk) : 0.85f;
                    } else if (lm == LedMode::Pulse || lm == LedMode::Vu || lm == LedMode::Spectrum) {
                        switch (static_cast<DmxRole>(f.role)) {
                            case DmxRole::Bass:  dim_mul = 0.08f + 0.92f * bass_; break;
                            case DmxRole::Mid:   dim_mul = 0.08f + 0.92f * mid_;  break;
                            case DmxRole::High:  dim_mul = 0.08f + 0.92f * high_; break;
                            case DmxRole::Left:  dim_mul = 0.08f + 0.92f * lvl_l_; break;
                            case DmxRole::Right: dim_mul = 0.08f + 0.92f * lvl_r_; break;
                            default:
                                dim_mul = std::min(1.0f, 0.12f + 0.88f * std::max(bass_, raw_pk));
                                break;
                        }
                    }
                }
            } else {
                // Independent mode: role still optionally modulates with audio if audio_strobe=0
                dim_mul = 1.0f;
            }

            if (!flash_active && !astrobe_active && cfg.strobe > 0U) {
                const auto prof = static_cast<DmxProfile>(f.profile);
                const bool has_hw_strobe = (prof == DmxProfile::Drgbws || prof == DmxProfile::Drgbwas ||
                                            prof == DmxProfile::Mh9 || prof == DmxProfile::Mh11);
                if (!has_hw_strobe && !sw_strobe_on) {
                    dim_mul = 0.0f;
                }
            }

            const float master = flash_active ? 1.0f
                : ((static_cast<float>(cfg.brightness) * 0.01f) * (static_cast<float>(f.max_bri) * 0.01f));
            const uint8_t dim_byte = static_cast<uint8_t>(std::min(255.0f, std::max(0.0f, dim_mul * master * 255.0f)));

            uint8_t wr = 0, wg = 0, wb = 0, ww = 0, wa = 0;
            extractRgbwa(cr, cg, cb, wr, wg, wb, ww, wa);

            auto scaleCh = [&](uint8_t v) -> uint8_t {
                return static_cast<uint8_t>((static_cast<uint32_t>(v) * dim_byte) / 255U);
            };
            auto setSlot = [&](uint16_t offset, uint8_t val) {
                const uint32_t idx = static_cast<uint32_t>(f.addr) + offset;
                if (idx >= 1U && idx <= kDmxUniverseSize) {
                    out_slots[idx] = val;
                }
            };

            const uint16_t fix_pan = (f.role == static_cast<uint8_t>(DmxRole::Right))
                ? static_cast<uint16_t>(65535U - pan16) : pan16;

            switch (static_cast<DmxProfile>(f.profile)) {
                case DmxProfile::Dim:
                    setSlot(0, dim_byte);
                    break;
                case DmxProfile::Rgb:
                    setSlot(0, scaleCh(cr)); setSlot(1, scaleCh(cg)); setSlot(2, scaleCh(cb));
                    break;
                case DmxProfile::Rgbw:
                    setSlot(0, scaleCh(wr)); setSlot(1, scaleCh(wg)); setSlot(2, scaleCh(wb)); setSlot(3, scaleCh(ww));
                    break;
                case DmxProfile::Rgbwa:
                    setSlot(0, scaleCh(wr)); setSlot(1, scaleCh(wg)); setSlot(2, scaleCh(wb));
                    setSlot(3, scaleCh(ww)); setSlot(4, scaleCh(wa));
                    break;
                case DmxProfile::Drgb:
                    setSlot(0, dim_byte);
                    setSlot(1, cr); setSlot(2, cg); setSlot(3, cb);
                    break;
                case DmxProfile::Drgbw:
                    setSlot(0, dim_byte);
                    setSlot(1, wr); setSlot(2, wg); setSlot(3, wb); setSlot(4, ww);
                    break;
                case DmxProfile::Drgbwa:
                    setSlot(0, dim_byte);
                    setSlot(1, wr); setSlot(2, wg); setSlot(3, wb); setSlot(4, ww); setSlot(5, wa);
                    break;
                case DmxProfile::Drgbws:
                    setSlot(0, dim_byte);
                    setSlot(1, wr); setSlot(2, wg); setSlot(3, wb); setSlot(4, ww);
                    setSlot(5, flash_active ? 0U : hw_strobe_dmx);
                    break;
                case DmxProfile::Drgbwas:
                    setSlot(0, dim_byte);
                    setSlot(1, wr); setSlot(2, wg); setSlot(3, wb); setSlot(4, ww); setSlot(5, wa);
                    setSlot(6, flash_active ? 0U : hw_strobe_dmx);
                    break;
                case DmxProfile::Mh9:
                    setSlot(0, static_cast<uint8_t>(fix_pan >> 8));
                    setSlot(1, static_cast<uint8_t>(tilt16 >> 8));
                    setSlot(2, mh_speed_dmx);
                    setSlot(3, dim_byte);
                    setSlot(4, flash_active ? 0U : hw_strobe_dmx);
                    setSlot(5, wr); setSlot(6, wg); setSlot(7, wb); setSlot(8, ww);
                    break;
                case DmxProfile::Mh11:
                    setSlot(0, static_cast<uint8_t>(fix_pan >> 8));
                    setSlot(1, static_cast<uint8_t>(fix_pan & 0xFFU));
                    setSlot(2, static_cast<uint8_t>(tilt16 >> 8));
                    setSlot(3, static_cast<uint8_t>(tilt16 & 0xFFU));
                    setSlot(4, mh_speed_dmx);
                    setSlot(5, dim_byte);
                    setSlot(6, flash_active ? 0U : hw_strobe_dmx);
                    setSlot(7, wr); setSlot(8, wg); setSlot(9, wb); setSlot(10, ww);
                    break;
                default:
                    break;
            }
        }

        // Raw channel overrides (applied after fixtures, cleared by blackout)
        for (size_t i = 0; i < kMaxOverrides; ++i) {
            if (overrides_[i].active && overrides_[i].ch >= 1U && overrides_[i].ch <= kDmxUniverseSize) {
                out_slots[overrides_[i].ch] = overrides_[i].val;
            }
        }
        return tx_slots;
    }

private:
    struct Override {
        uint16_t ch;
        uint8_t val;
        uint8_t active;
    };

    Override overrides_[kMaxOverrides] = {};
    float bass_ = 0.0f;
    float mid_ = 0.0f;
    float high_ = 0.0f;
    float lvl_l_ = 0.0f;
    float lvl_r_ = 0.0f;
    float bass_slow_ = 0.0f;
    float mh_phase_ = 0.0f;
    float led_phase_ = 0.0f;
    float mh_cur_pan_ = 0.5f;
    float mh_cur_tilt_ = 0.5f;
    float mh_target_pan_ = 0.5f;
    float mh_target_tilt_ = 0.5f;
    uint32_t mh_prng_ = 0x13572468U;
    uint32_t strobe_acc_ms_ = 0U;
    uint16_t beat_cooldown_ms_ = 0U;
    uint16_t astrobe_flash_ms_ = 0U;
    uint16_t flash_ms_ = 0U;
    bool flash_hold_ = false;
};

} // namespace a2dp_dsp
