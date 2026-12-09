declare name "ADAU1701 Dynamic Bass Boost + 3-Band EQ + Anti-Fatigue";
declare author "A2DP-DSP Project";
declare version "2.0.0";
declare description "Psychoacoustic 2f/3f Dynamic Bass Boost, 3-band Tone EQ, 3500 Hz ear-comfort dip, perceptual master volume, and stereo limiter";

// -----------------------------------------------------------------------------
// RÉFÉRENCE UNIQUEMENT : le DSP embarqué est main/dsp/dynamic_bass_dsp.h, écrit
// à la main. Il ajoute des étages absents d'ici (Mix/Karaoké, écho, passe-haut
// micro, double PEQ 15 bandes). Ce fichier décrit seulement le cœur Dynamic Bass
// + EQ 3 bandes + Confort + limiteur. dsp/compile_faust.sh génère une
// référence dans dsp/generated/ et n'écrase jamais le firmware.
// -----------------------------------------------------------------------------

import("stdfaust.lib");

// =============================================================================
// UI Controls (labels must match main/params/dsp_params.cpp & web_tuner.html)
// =============================================================================
bypass_btn = checkbox("bypass");

sub_freq   = hslider("sub_freq",   48.0,  25.0,  90.0, 1.0)  : si.smoo;
bass_freq  = hslider("bass_freq",  95.0,  60.0, 160.0, 1.0)  : si.smoo;
bass_gain  = hslider("bass_gain",   6.0,   0.0,  12.0, 0.1)  : si.smoo;

harm_drive = hslider("harm_drive",  2.5,   0.5,   6.0, 0.1)  : si.smoo;
harm_mix   = hslider("harm_mix",   0.35,   0.0,   1.0, 0.01) : si.smoo;
harm_lo    = hslider("harm_lo",   100.0,  70.0, 160.0, 1.0)  : si.smoo;
harm_hi    = hslider("harm_hi",   240.0, 160.0, 400.0, 5.0)  : si.smoo;

dyn_thresh = hslider("dyn_thresh",-18.0, -40.0,  -3.0, 0.5)  : si.smoo;
dyn_ratio  = hslider("dyn_ratio",  0.75,   0.0,   1.0, 0.05) : si.smoo;
att_ms     = hslider("att_ms",      6.0,   1.0,  50.0, 0.5);
rel_ms     = hslider("rel_ms",    140.0,  30.0, 500.0, 5.0);

out_gain   = hslider("out_gain",   -1.5, -24.0,   6.0, 0.5)  : si.smoo;

// 3-Band Tone Equalizer
eq_bass    = hslider("eq_bass",     0.0, -12.0,  12.0, 0.5)  : si.smoo;
eq_mid     = hslider("eq_mid",      0.0, -12.0,  12.0, 0.5)  : si.smoo;
eq_treble  = hslider("eq_treble",   0.0, -12.0,  12.0, 0.5)  : si.smoo;

// Anti-Fatigue / Ear-Comfort Mode (3500 Hz ear-canal resonance attenuation)
comfort_en   = checkbox("comfort");
comfort_db   = hslider("comfort_db",   4.0,   0.0,   9.0, 0.5);
comfort_freq = hslider("comfort_freq",3500.0,2500.0,5000.0,50.0) : si.smoo;

// Perceptual Master Volume (0% = mute, 100% = unity)
master_vol = hslider("master_vol", 80.0,   0.0, 100.0, 1.0);

// =============================================================================
// DSP Building Blocks
// =============================================================================
soft_ceil(x) = select2(ax > 0.90, x, s * (0.90 + 0.10 * ma.tanh((ax - 0.90) / 0.10)))
with {
    ax = abs(x);
    s  = select2(x >= 0.0, -1.0, 1.0);
};

synth_harmonics(bass) = (ma.tanh(d) + 0.45 * (abs(d) / (1.0 + abs(d))))
                        : fi.highpass(2, harm_lo)
                        : fi.lowpass(2, harm_hi)
with {
    d = bass * harm_drive;
};

tone_and_comfort_eq = fi.lowshelf(2, eq_bass, 120.0)
                    : fi.peak_eq_cq(eq_mid, 1000.0, 0.85)
                    : fi.highshelf(2, eq_treble, 6500.0)
                    : fi.peak_eq_cq(comfort_cut, comfort_freq, 1.4)
with {
    comfort_cut = ((comfort_en >= 0.5) * (-comfort_db)) : si.smoo;
};

dynamic_bass_stereo(inL, inR) = outL, outR
with {
    // 1. Subsonic protection on stereo main path
    mainL = inL : fi.highpass(2, sub_freq);
    mainR = inR : fi.highpass(2, sub_freq);

    // 2. Mono bass extraction
    bass = 0.5 * (mainL + mainR) : fi.lowpass(2, bass_freq);

    // 3. Envelope follower & dynamic loudness factor (AGC)
    env = bass : an.amp_follower_ar(att_ms * 0.001, rel_ms * 0.001);
    thresh_lin = max(ba.db2linear(dyn_thresh), 0.00001);
    over = max(env / thresh_lin, 1.0);
    dyn_factor = max(0.15, pow(over, -dyn_ratio));

    // 4. Parallel dynamic fundamental boost + psychoacoustic 2f/3f harmonics
    shelf_add = (ba.db2linear(bass_gain) - 1.0) * dyn_factor * bass;
    harm_add  = synth_harmonics(bass) * harm_mix * dyn_factor;
    bass_add  = shelf_add + harm_add;

    // 5. 3-Band Tone EQ + 3500 Hz Anti-Fatigue Comfort Filter
    eqL = (mainL + bass_add) : tone_and_comfort_eq;
    eqR = (mainR + bass_add) : tone_and_comfort_eq;

    // 6. Output trim + perceptual audio-taper master volume
    trim = ba.db2linear(out_gain);
    vol_lin = select2(master_vol <= 0.5, pow(master_vol * 0.01, 2.5), 0.0) : si.smoo;
    mixL = eqL * trim * vol_lin;
    mixR = eqR * trim * vol_lin;

    // 7. Stereo-linked protective limiter + knee soft-ceiling
    peak = max(abs(mixL), abs(mixR));
    lim_env = peak : an.amp_follower_ar(0.0005, 0.080);
    ceil_lvl = 0.944;
    lim_gain = min(1.0, ceil_lvl / max(lim_env, ceil_lvl));

    procL = soft_ceil(mixL * lim_gain);
    procR = soft_ceil(mixR * lim_gain);

    // Click-free bypass crossfade
    bp = bypass_btn : si.smoo;
    outL = procL * (1.0 - bp) + inL * bp;
    outR = procR * (1.0 - bp) + inR * bp;
};

process = dynamic_bass_stereo;
