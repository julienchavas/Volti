#pragma once

// =============================================================================
// DynamicBassDSP - FaustStream-compatible C++ DSP class
// Implements the full topology defined in dsp/dynamic_bass.dsp:
//   1. 2nd-order Butterworth subsonic HPF on stereo main path
//   2. Mono bass extraction LPF + Attack/Release AGC envelope
//   3. Psychoacoustic 2f/3f harmonic synthesis (tanh + soft-rect + bandpass)
//   4. 3-Band Tone Equalizer (Bass 120 Hz, Mid 1000 Hz, Treble 6500 Hz)
//   5. Anti-Fatigue / Comfort Mode (3500 Hz ear-canal resonance dip)
//   6. Listening FX: stereo width / mono, voice clarity (mid/side), volume-tracking
//      loudness, night-mode compressor (SigmaStudio-style blocks)
//   7. Perceptual master volume (0..100%) + output trim + stereo limiter
//   8. Output stage, never bypassed: Linkwitz-Riley 24 dB/oct crossover
//      (L = highs, R = lows) + alignment delay
//
// Zero heap allocation inside DSP state; runs natively in internal SRAM on
// ESP32 (Xtensa FPU) and ESP32-S31 (RISC-V FPU) without PSRAM.
// =============================================================================

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "dsp/peq_types.h"
#include "led/led_types.h"

#ifndef FAUSTFLOAT
#define FAUSTFLOAT float
#endif

class DynamicBassDSP : public dsp {
public:
    DynamicBassDSP() {
        instanceResetUserInterface();
        instanceConstants(44100);
        instanceClear();
    }

    virtual ~DynamicBassDSP() { std::free(fXoBuf); }

    static void metadata(Meta* m) {
        if (!m) return;
        m->declare("name", "ADAU1701 Dynamic Bass Boost + 3-Band EQ + Anti-Fatigue");
        m->declare("author", "A2DP-DSP Project");
        m->declare("version", "2.0.0");
    }

    static void classInit(int sample_rate) {
        (void)sample_rate;
    }

    int getNumInputs() override { return 2; }
    int getNumOutputs() override { return 2; }

    void instanceConstants(int sample_rate) {
        fSampleRate = (sample_rate > 0) ? sample_rate : 44100;
        const float fs = static_cast<float>(fSampleRate);

        // ~7 ms per-sample smoothing pole for click-free scalar UI changes
        fSmoothCoeff = expf(-1.0f / (0.007f * fs));

        // Limiter time constants: 0.5 ms attack, 80 ms release
        fLimAttCoeff = expf(-1.0f / (0.0005f * fs));
        fLimRelCoeff = expf(-1.0f / (0.080f * fs));

        // Vocal/Karaoke HPF (100 Hz Butterworth 2nd-order) & warm echo LPF poles
        fMicHpfL.setButterworthHPF(fs, 100.0f);
        fMicHpfR.setButterworthHPF(fs, 100.0f);
        fEchoInLpCoeff  = expf(-2.0f * static_cast<float>(M_PI) * 3200.0f / fs);
        fEchoOutLpCoeff = expf(-2.0f * static_cast<float>(M_PI) * 4500.0f / fs);

        // Fixed listening FX: voice presence on the mid signal, width boost kept above 200 Hz
        fVoiceEq.setPeakingEQ(fs, 2500.0f, 5.0f, 0.8f);
        fWidthHp.setButterworthHPF(fs, 200.0f);
        // Night compressor: 5 ms attack, 300 ms release, ~3 ms gain glide
        fNightAttCoeff = expf(-1.0f / (0.005f * fs));
        fNightRelCoeff = expf(-1.0f / (0.300f * fs));
        fNightSlew     = 1.0f - expf(-1.0f / (0.003f * fs));
        fCachedLoudBass   = -1.0f;
        fCachedLoudTreble = -1.0f;
        fCachedXoFreq     = -1.0f;
        fCachedXoDelay    = 999.0f;

        // Force coefficient refresh on next compute()
        fCachedSubFreq     = -1.0f;
        fCachedBassFreq    = -1.0f;
        fCachedHarmLo      = -1.0f;
        fCachedHarmHi      = -1.0f;
        fCachedAttMs       = -1.0f;
        fCachedRelMs       = -1.0f;
        fCachedEqBass      = 999.0f;
        fCachedEqMid       = 999.0f;
        fCachedEqTreble    = 999.0f;
        fCachedComfortCut  = 999.0f;
        fCachedComfortFreq = -1.0f;

        updateFilterCoefficients();
        updateEqCoefficients();
        fUserPeq.updateAll(fs);
        fCalPeq.updateAll(fs);
    }

    void instanceResetUserInterface() {
        fBypass      = 0.0f;
        fSubFreq     = 48.0f;
        fBassFreq    = 95.0f;
        fBassGainDb  = 6.0f;
        fHarmDrive   = 2.5f;
        fHarmMix     = 0.35f;
        fHarmLo      = 100.0f;
        fHarmHi      = 240.0f;
        fDynThresh   = -18.0f;
        fDynRatio    = 0.75f;
        fAttMs       = 6.0f;
        fRelMs       = 140.0f;
        fOutGainDb   = -1.5f;
        fEqBassDb    = 0.0f;
        fEqMidDb     = 0.0f;
        fEqTrebleDb  = 0.0f;
        fComfort     = 0.0f;
        fComfortDb   = 4.0f;
        fComfortFreq = 3500.0f;
        fMasterVol   = 80.0f;
        fBtMix       = 100.0f;
        fAuxMix      = 100.0f;
        fMicHpf      = 1.0f;
        fEchoMix     = 0.0f;
        fEchoMs      = 160.0f;
        fLoudness    = 0.0f;
        fNight       = 0.0f;
        fVoice       = 0.0f;
        fWidth       = 100.0f;
        fXover       = 0.0f;
        fXoFreq      = 2000.0f;
        fXoDelay     = 0.0f;
        fEqMode      = 0U;
        fCalEnabled  = false;
        a2dp_dsp::defaultPeqBands(fUserPeq.cfg);
        a2dp_dsp::defaultPeqBands(fCalPeq.cfg);
    }

    void setEqMode(uint8_t mode) {
        fEqMode = (mode != 0U) ? 1U : 0U;
    }

    void setCalEnabled(bool en) {
        fCalEnabled = en;
    }

    /// The A2DP library applies the phone (AVRCP) volume before the DSP: Loudness and
    /// Night mode need it to know the real listening level of Bluetooth audio.
    void setBtVolumePct(uint8_t pct) {
        fBtAttDb.store(btVolumeToAttDb(pct), std::memory_order_relaxed);
    }

    /// compute() serves both Bluetooth and AUX; only Bluetooth carries the phone volume.
    void setInputIsBt(bool is_bt) {
        fInputIsBt = is_bt;
    }

#if A2DP_DSP_ENABLE_LINE_OUT
    // Captures interleaved dual-mono PCM immediately before the output crossover.
    // The caller supplies and owns a buffer for this processing block.
    void setLineOutBuffer(int16_t* pcm, size_t frames) {
        fLineOut = pcm;
        fLineOutCapacity = frames;
        fLineOutFrames = 0;
    }
    size_t lineOutFrames() const { return fLineOutFrames; }
#endif

    /// Routes PCM written straight to I2S (chimes, test tone) through the crossover,
    /// so a bi-amped tweeter never receives full-range signal.
    void outputStageInt16(int16_t* interleaved, int frames) {
        updateOutputStage();
        if (!interleaved) return;
        if (fXover < 0.5f
#if A2DP_DSP_ENABLE_LINE_OUT
            && !fLineOut
#endif
        ) return;
        for (int i = 0; i < frames; ++i) {
            float l = static_cast<float>(interleaved[i * 2]) * (1.0f / 32768.0f);
            float r = static_cast<float>(interleaved[i * 2 + 1]) * (1.0f / 32768.0f);
            outputStage(l, r);
            if (fXover >= 0.5f) {
                interleaved[i * 2]     = static_cast<int16_t>(l * 32767.0f);
                interleaved[i * 2 + 1] = static_cast<int16_t>(r * 32767.0f);
            }
        }
    }

    /// Library volume curve (A2DPDefaultVolumeControl): 1.4^(12·(x-1)) ≈ 35 dB of range.
    static float btVolumeToAttDb(uint8_t pct) {
        if (pct == 0U) return 40.0f;
        if (pct >= 100U) return 0.0f;
        return 35.07f * (1.0f - static_cast<float>(pct) * 0.01f);
    }

    void setPeqBand(bool is_cal, size_t idx, const a2dp_dsp::PeqBandConfig& cfg) {
        if (idx >= a2dp_dsp::kPeqBandCount) return;
        StereoPeqBank& bank = is_cal ? fCalPeq : fUserPeq;
        bank.cfg[idx] = cfg;
        bank.updateBand(idx, static_cast<float>(fSampleRate));
    }

    void resetPeqBank(bool is_cal) {
        StereoPeqBank& bank = is_cal ? fCalPeq : fUserPeq;
        a2dp_dsp::defaultPeqBands(bank.cfg);
        bank.updateAll(static_cast<float>(fSampleRate));
        bank.resetStates();
    }

    void instanceClear() override {
        fSubL.reset();
        fSubR.reset();
        fBassLP.reset();
        fHarmHP.reset();
        fHarmLP.reset();
        fEqBassL.reset();
        fEqBassR.reset();
        fEqMidL.reset();
        fEqMidR.reset();
        fEqTrebleL.reset();
        fEqTrebleR.reset();
        fComfortL.reset();
        fComfortR.reset();
        fMicHpfL.reset();
        fMicHpfR.reset();
        fVoiceEq.reset();
        fWidthHp.reset();
        fLoudBL.reset();
        fLoudBR.reset();
        fLoudTL.reset();
        fLoudTR.reset();
        fXoHp1.reset();
        fXoHp2.reset();
        fXoLp1.reset();
        fXoLp2.reset();
        if (fXoBuf) std::memset(fXoBuf, 0, kXoBufSize * sizeof(float));
        fNightEnv  = 0.0f;
        fNightGain = 1.0f;
        fUserPeq.resetStates();
        fCalPeq.resetStates();
        clearEchoState();
        fBassEnv = 0.0f;
        fLimEnv  = 0.0f;
        fLedPrevMono = 0.0f;
        fLedMidEnv = 0.0f;
        fLedHighEnv = 0.0f;
        fLedBandPacked.store(0U, std::memory_order_relaxed);
        fLedStereoPacked.store(0U, std::memory_order_relaxed);

        // Initialize smoothed states to current UI targets so startup has no ramp artifact
        fSmBypass      = fBypass;
        fSmBassGainDb  = fBassGainDb;
        fSmHarmDrive   = fHarmDrive;
        fSmHarmMix     = fHarmMix;
        fSmDynThresh   = fDynThresh;
        fSmDynRatio    = fDynRatio;
        fSmOutGainDb   = fOutGainDb;
        fSmVolLin      = volPctToLin(fMasterVol);
        fSmBtMix       = fBtMix * 0.01f;
        fSmAuxMix      = fAuxMix * 0.01f;
        fSmMicHpf      = (fMicHpf >= 0.5f) ? 1.0f : 0.0f;
        fSmEchoMix     = fEchoMix * 0.01f;

        fSmEqBass      = fEqBassDb;
        fSmEqMid       = fEqMidDb;
        fSmEqTreble    = fEqTrebleDb;
        fSmComfortCut  = (fComfort >= 0.5f) ? -fComfortDb : 0.0f;
        fSmComfortFreq = fComfortFreq;
        fSmWidth       = widthTarget();
        fSmVoice       = (fVoice >= 0.5f) ? 1.0f : 0.0f;
        fSmNight       = (fNight >= 0.5f) ? 1.0f : 0.0f;

        fCachedEqBass      = 999.0f;
        fCachedEqMid       = 999.0f;
        fCachedEqTreble    = 999.0f;
        fCachedComfortCut  = 999.0f;
        fCachedComfortFreq = -1.0f;
        updateEqCoefficients();
    }

    void init(int sample_rate) override {
        classInit(sample_rate);
        instanceInit(sample_rate);
    }

    virtual void instanceInit(int sample_rate) {
        instanceConstants(sample_rate);
        instanceResetUserInterface();
        instanceClear();
    }

    void buildUserInterface(UI* ui_interface) override {
        if (!ui_interface) return;
        ui_interface->openVerticalBox("ADAU1701 Dynamic Bass + 3-Band EQ");
        ui_interface->addCheckButton("bypass", &fBypass);
        ui_interface->addHorizontalSlider("sub_freq",     &fSubFreq,     48.0f,  25.0f,  90.0f, 1.0f);
        ui_interface->addHorizontalSlider("bass_freq",    &fBassFreq,    95.0f,  60.0f, 160.0f, 1.0f);
        ui_interface->addHorizontalSlider("bass_gain",    &fBassGainDb,   6.0f,   0.0f,  12.0f, 0.1f);
        ui_interface->addHorizontalSlider("harm_drive",   &fHarmDrive,    2.5f,   0.5f,   6.0f, 0.1f);
        ui_interface->addHorizontalSlider("harm_mix",     &fHarmMix,     0.35f,   0.0f,   1.0f, 0.01f);
        ui_interface->addHorizontalSlider("harm_lo",      &fHarmLo,     100.0f,  70.0f, 160.0f, 1.0f);
        ui_interface->addHorizontalSlider("harm_hi",      &fHarmHi,     240.0f, 160.0f, 400.0f, 5.0f);
        ui_interface->addHorizontalSlider("dyn_thresh",   &fDynThresh,  -18.0f, -40.0f,  -3.0f, 0.5f);
        ui_interface->addHorizontalSlider("dyn_ratio",    &fDynRatio,    0.75f,   0.0f,   1.0f, 0.05f);
        ui_interface->addHorizontalSlider("att_ms",       &fAttMs,        6.0f,   1.0f,  50.0f, 0.5f);
        ui_interface->addHorizontalSlider("rel_ms",       &fRelMs,      140.0f,  30.0f, 500.0f, 5.0f);
        ui_interface->addHorizontalSlider("out_gain",     &fOutGainDb,   -1.5f, -24.0f,   6.0f, 0.5f);
        ui_interface->addHorizontalSlider("eq_bass",      &fEqBassDb,     0.0f, -12.0f,  12.0f, 0.5f);
        ui_interface->addHorizontalSlider("eq_mid",       &fEqMidDb,      0.0f, -12.0f,  12.0f, 0.5f);
        ui_interface->addHorizontalSlider("eq_treble",    &fEqTrebleDb,   0.0f, -12.0f,  12.0f, 0.5f);
        ui_interface->addCheckButton("comfort", &fComfort);
        ui_interface->addHorizontalSlider("comfort_db",   &fComfortDb,    4.0f,   0.0f,   9.0f, 0.5f);
        ui_interface->addHorizontalSlider("comfort_freq", &fComfortFreq,3500.0f,2500.0f,5000.0f,50.0f);
        ui_interface->addHorizontalSlider("master_vol",   &fMasterVol,   80.0f,   0.0f, 100.0f, 1.0f);
        ui_interface->addHorizontalSlider("bt_mix",       &fBtMix,      100.0f,   0.0f, 100.0f, 1.0f);
        ui_interface->addHorizontalSlider("aux_mix",      &fAuxMix,     100.0f,   0.0f, 200.0f, 1.0f);
        ui_interface->addCheckButton("mic_hpf", &fMicHpf);
        ui_interface->addHorizontalSlider("echo_mix",     &fEchoMix,      0.0f,   0.0f, 100.0f, 1.0f);
        ui_interface->addHorizontalSlider("echo_ms",      &fEchoMs,     160.0f,  60.0f, 250.0f, 5.0f);
        ui_interface->addCheckButton("loudness", &fLoudness);
        ui_interface->addCheckButton("night", &fNight);
        ui_interface->addCheckButton("voice", &fVoice);
        ui_interface->addHorizontalSlider("width",        &fWidth,      100.0f,   0.0f, 200.0f, 1.0f);
        ui_interface->addCheckButton("xover", &fXover);
        ui_interface->addHorizontalSlider("xo_freq",      &fXoFreq,    2000.0f,  40.0f,4000.0f, 1.0f);
        ui_interface->addHorizontalSlider("xo_delay",     &fXoDelay,      0.0f, -10.0f,  10.0f, 0.1f);
        ui_interface->closeBox();
    }

    void compute(int count, FAUSTFLOAT** inputs, FAUSTFLOAT** outputs) override {
        if (count <= 0 || !inputs || !outputs || !inputs[0] || !inputs[1] || !outputs[0] || !outputs[1]) {
            return;
        }

        const FAUSTFLOAT* in0 = inputs[0];
        const FAUSTFLOAT* in1 = inputs[1];
        FAUSTFLOAT* out0 = outputs[0];
        FAUSTFLOAT* out1 = outputs[1];

        updateFilterCoefficients();

        // Fast bypass path: skip all biquad/nonlinear math when fully bypassed
        if (fBypass >= 0.5f && fSmBypass >= 0.999f) {
            fSmBypass = 1.0f;
            float bpPeakL = 0.0f, bpPeakR = 0.0f;
            for (int i = 0; i < count; ++i) {
                float l = static_cast<float>(in0[i]);
                float r = static_cast<float>(in1[i]);
                bpPeakL = fmaxf(bpPeakL, fabsf(l));
                bpPeakR = fmaxf(bpPeakR, fabsf(r));
                outputStage(l, r);
                out0[i] = static_cast<FAUSTFLOAT>(l);
                out1[i] = static_cast<FAUSTFLOAT>(r);
            }
            const float pk = fmaxf(bpPeakL, bpPeakR);
            publishLedMetrics(pk, pk * 0.5f, 0.0f, pk, bpPeakL, bpPeakR, 0.0f);
            return;
        }

        const float fs = static_cast<float>(fSampleRate);
        const float fxAttDb = fInputIsBt ? fBtAttDb.load(std::memory_order_relaxed) : 0.0f;
        const float kCeil = 0.944f;

        constexpr int kSubBlock = 64;
        int offset = 0;

        while (offset < count) {
            const int n = std::min(kSubBlock, count - offset);

            // Smooth scalar targets once per sub-block (~1.45 ms at 44.1 kHz)
            // so powf() / expf() never run per sample.
            const float subCoeff = expf(-static_cast<float>(n) / (0.012f * fs));
            const float targetComfortCut = (fComfort >= 0.5f) ? -fComfortDb : 0.0f;
            const float targetVolLin = volPctToLin(fMasterVol);

            fSmBypass      = smoothStep(fSmBypass,      fBypass,          subCoeff, 1e-4f);
            fSmBassGainDb  = smoothStep(fSmBassGainDb,  fBassGainDb,      subCoeff, 1e-3f);
            fSmHarmDrive   = smoothStep(fSmHarmDrive,   fHarmDrive,       subCoeff, 1e-4f);
            fSmHarmMix     = smoothStep(fSmHarmMix,     fHarmMix,         subCoeff, 1e-4f);
            fSmDynThresh   = smoothStep(fSmDynThresh,   fDynThresh,       subCoeff, 1e-3f);
            fSmDynRatio    = smoothStep(fSmDynRatio,    fDynRatio,        subCoeff, 1e-4f);
            fSmOutGainDb   = smoothStep(fSmOutGainDb,   fOutGainDb,       subCoeff, 1e-3f);
            fSmVolLin      = smoothStep(fSmVolLin,      targetVolLin,     subCoeff, 1e-6f);
            if (targetVolLin == 0.0f && fSmVolLin < 1.0e-6f) {
                fSmVolLin = 0.0f;
            }
            fSmEqBass      = smoothStep(fSmEqBass,      fEqBassDb,        subCoeff, 1e-3f);
            fSmEqMid       = smoothStep(fSmEqMid,       fEqMidDb,         subCoeff, 1e-3f);
            fSmEqTreble    = smoothStep(fSmEqTreble,    fEqTrebleDb,      subCoeff, 1e-3f);
            fSmComfortCut  = smoothStep(fSmComfortCut,  targetComfortCut, subCoeff, 1e-3f);
            fSmComfortFreq = smoothStep(fSmComfortFreq, fComfortFreq,     subCoeff, 0.1f);
            updateEqCoefficients();
            prepareFx(subCoeff, fxAttDb);

            // Sub-block precomputed gains & dynamic loudness AGC factor
            const float threshLin = fmaxf(db2lin(fSmDynThresh), 1.0e-5f);
            const float over = fmaxf(fBassEnv / threshLin, 1.0f);
            const float dynFactor = fmaxf(0.15f, powf(over, -fSmDynRatio));
            const float shelfMul = fmaxf(0.0f, db2lin(fSmBassGainDb) - 1.0f);
            const float harmGain = fSmHarmMix * dynFactor;
            const float shelfGain = shelfMul * dynFactor;
            const float harmDrive = fSmHarmDrive;
            const float totalGain = db2lin(fSmOutGainDb) * fSmVolLin;
            const float bp = fSmBypass;
            const float wet = 1.0f - bp;

            float blkPeakL = 0.0f, blkPeakR = 0.0f;
            float blkMid = 0.0f, blkHigh = 0.0f;

            for (int j = 0; j < n; ++j) {
                const int i = offset + j;
                const float inL = static_cast<float>(in0[i]);
                const float inR = static_cast<float>(in1[i]);

                // 1. Subsonic protection on stereo main path
                const float mainL = fSubL.process(inL);
                const float mainR = fSubR.process(inR);

                // 2. Mono bass extraction
                const float bass = fBassLP.process(0.5f * (mainL + mainR));

                // 3. Attack/Release envelope follower on extracted bass
                const float rect = fabsf(bass);
                if (rect > fBassEnv) {
                    fBassEnv = fBassAttCoeff * fBassEnv + (1.0f - fBassAttCoeff) * rect;
                } else {
                    fBassEnv = fBassRelCoeff * fBassEnv + (1.0f - fBassRelCoeff) * rect;
                }

                // 4. Parallel dynamic fundamental boost + psychoacoustic 2f/3f harmonic synthesis
                const float d = bass * harmDrive;
                const float ad = fabsf(d);
                const float rawHarm = fastTanh(d) + 0.45f * (ad / (1.0f + ad));
                const float cleanHarm = fHarmLP.process(fHarmHP.process(rawHarm));

                const float bassAdd = shelfGain * bass + cleanHarm * harmGain;

                // 5. User EQ (3-Band or 15-Band PEQ) + 3500 Hz Comfort Dip + REW Calibration
                float eqL = mainL + bassAdd;
                float eqR = mainR + bassAdd;

                if (fEqMode != 0U) {
                    fUserPeq.processSample(eqL, eqR);
                    eqL = fComfortL.process(eqL);
                    eqR = fComfortR.process(eqR);
                } else {
                    eqL = fComfortL.process(fEqTrebleL.process(fEqMidL.process(fEqBassL.process(eqL))));
                    eqR = fComfortR.process(fEqTrebleR.process(fEqMidR.process(fEqBassR.process(eqR))));
                }
                musicFx(eqL, eqR);
                if (fCalEnabled) {
                    fCalPeq.processSample(eqL, eqR);
                }

                // 6. Output trim + perceptual master volume
                const float mixL = eqL * totalGain;
                const float mixR = eqR * totalGain;

                // 7. Stereo-linked protective limiter + transparent knee soft-ceiling
                const float peak = fmaxf(fabsf(mixL), fabsf(mixR));
                if (peak > fLimEnv) {
                    fLimEnv = fLimAttCoeff * fLimEnv + (1.0f - fLimAttCoeff) * peak;
                } else {
                    fLimEnv = fLimRelCoeff * fLimEnv + (1.0f - fLimRelCoeff) * peak;
                }
                const float limGain = (fLimEnv > kCeil) ? (kCeil / fLimEnv) : 1.0f;

                const float procL = softCeil(mixL * limGain);
                const float procR = softCeil(mixR * limGain);

                float outSmpL = procL * wet + inL * bp;
                float outSmpR = procR * wet + inR * bp;
                outputStage(outSmpL, outSmpR);
                out0[i] = static_cast<FAUSTFLOAT>(outSmpL);
                out1[i] = static_cast<FAUSTFLOAT>(outSmpR);

                const float aL = fabsf(outSmpL);
                const float aR = fabsf(outSmpR);
                if (aL > blkPeakL) blkPeakL = aL;
                if (aR > blkPeakR) blkPeakR = aR;
                const float mono = 0.5f * (mainL + mainR);
                const float midVal = fabsf(mono - bass);
                const float highVal = fabsf(mono - fLedPrevMono);
                fLedPrevMono = mono;
                if (midVal > blkMid) blkMid = midVal;
                if (highVal > blkHigh) blkHigh = highVal;
            }

            fLedMidEnv = (blkMid > fLedMidEnv) ? (0.45f * blkMid + 0.55f * fLedMidEnv) : (0.12f * blkMid + 0.88f * fLedMidEnv);
            fLedHighEnv = (blkHigh > fLedHighEnv) ? (0.45f * blkHigh + 0.55f * fLedHighEnv) : (0.12f * blkHigh + 0.88f * fLedHighEnv);
            const float limRed = (fLimEnv > kCeil) ? fminf(1.0f, (fLimEnv - kCeil) * 3.0f) : 0.0f;
            publishLedMetrics(fBassEnv * 1.35f, fLedMidEnv * 1.4f, fLedHighEnv * 1.6f,
                              fmaxf(blkPeakL, blkPeakR), blkPeakL, blkPeakR, limRed);

            offset += n;
        }
    }

    /**
     * @brief Simultaneous Karaoke / Mix processing path.
     * BT passes through Subsonic HPF + Dynamic Bass Boost + 3-Band EQ + Comfort.
     * AUX/Mic bypasses Dynamic Bass Boost and passes through Vocal HPF (100 Hz)
     * and optional warm mono echo before summing into the shared protective limiter.
     * Either input pair (btL/btR or auxL/auxR) may be nullptr when absent/paused.
     */
    void processMix(int count,
                    const float* btL, const float* btR,
                    const float* auxL, const float* auxR,
                    float* outL, float* outR) {
        if (count <= 0 || !outL || !outR) {
            return;
        }

        const bool hasBt  = (btL != nullptr && btR != nullptr);
        const bool hasAux = (auxL != nullptr && auxR != nullptr);

        updateFilterCoefficients();

        // Fast bypass path: sum BT and AUX mix levels with soft ceiling
        if (fBypass >= 0.5f && fSmBypass >= 0.999f) {
            fSmBypass = 1.0f;
            const float btG  = fmaxf(0.0f, fBtMix * 0.01f);
            const float auxG = fmaxf(0.0f, fAuxMix * 0.01f);
            fSmBtMix  = btG;
            fSmAuxMix = auxG;
            float bpPeakL = 0.0f, bpPeakR = 0.0f;
            for (int i = 0; i < count; ++i) {
                const float rawBtL  = hasBt ? btL[i] : 0.0f;
                const float rawBtR  = hasBt ? btR[i] : 0.0f;
                const float rawAuxL = hasAux ? auxL[i] : 0.0f;
                const float rawAuxR = hasAux ? auxR[i] : 0.0f;
                float l = softCeil(rawBtL * btG + rawAuxL * auxG);
                float r = softCeil(rawBtR * btG + rawAuxR * auxG);
                bpPeakL = fmaxf(bpPeakL, fabsf(l));
                bpPeakR = fmaxf(bpPeakR, fabsf(r));
                outputStage(l, r);
                outL[i] = l;
                outR[i] = r;
            }
            const float pk = fmaxf(bpPeakL, bpPeakR);
            publishLedMetrics(pk, pk * 0.5f, 0.0f, pk, bpPeakL, bpPeakR, 0.0f);
            return;
        }

        const float fs = static_cast<float>(fSampleRate);
        const float fxAttDb = fBtAttDb.load(std::memory_order_relaxed);
        const float kCeil = 0.944f;

        constexpr int kSubBlock = 64;
        int offset = 0;

        while (offset < count) {
            const int n = std::min(kSubBlock, count - offset);

            const float subCoeff         = expf(-static_cast<float>(n) / (0.012f * fs));
            const float targetComfortCut = (fComfort >= 0.5f) ? -fComfortDb : 0.0f;
            const float targetVolLin     = volPctToLin(fMasterVol);
            const float targetBtMix      = fminf(fmaxf(fBtMix * 0.01f, 0.0f), 1.0f);
            const float targetAuxMix     = fminf(fmaxf(fAuxMix * 0.01f, 0.0f), 2.0f);
            const float targetMicHpf     = (fMicHpf >= 0.5f) ? 1.0f : 0.0f;
            const float targetEchoMix    = fminf(fmaxf(fEchoMix * 0.01f, 0.0f), 1.0f);

            fSmBypass      = smoothStep(fSmBypass,      fBypass,          subCoeff, 1e-4f);
            fSmBassGainDb  = smoothStep(fSmBassGainDb,  fBassGainDb,      subCoeff, 1e-3f);
            fSmHarmDrive   = smoothStep(fSmHarmDrive,   fHarmDrive,       subCoeff, 1e-4f);
            fSmHarmMix     = smoothStep(fSmHarmMix,     fHarmMix,         subCoeff, 1e-4f);
            fSmDynThresh   = smoothStep(fSmDynThresh,   fDynThresh,       subCoeff, 1e-3f);
            fSmDynRatio    = smoothStep(fSmDynRatio,    fDynRatio,        subCoeff, 1e-4f);
            fSmOutGainDb   = smoothStep(fSmOutGainDb,   fOutGainDb,       subCoeff, 1e-3f);
            fSmVolLin      = smoothStep(fSmVolLin,      targetVolLin,     subCoeff, 1e-6f);
            if (targetVolLin == 0.0f && fSmVolLin < 1.0e-6f) {
                fSmVolLin = 0.0f;
            }
            fSmEqBass      = smoothStep(fSmEqBass,      fEqBassDb,        subCoeff, 1e-3f);
            fSmEqMid       = smoothStep(fSmEqMid,       fEqMidDb,         subCoeff, 1e-3f);
            fSmEqTreble    = smoothStep(fSmEqTreble,    fEqTrebleDb,      subCoeff, 1e-3f);
            fSmComfortCut  = smoothStep(fSmComfortCut,  targetComfortCut, subCoeff, 1e-3f);
            fSmComfortFreq = smoothStep(fSmComfortFreq, fComfortFreq,     subCoeff, 0.1f);
            fSmBtMix       = smoothStep(fSmBtMix,       targetBtMix,      subCoeff, 1e-4f);
            fSmAuxMix      = smoothStep(fSmAuxMix,      targetAuxMix,     subCoeff, 1e-4f);
            fSmMicHpf      = smoothStep(fSmMicHpf,      targetMicHpf,     subCoeff, 1e-4f);
            fSmEchoMix     = smoothStep(fSmEchoMix,     targetEchoMix,    subCoeff, 1e-4f);
            updateEqCoefficients();
            prepareFx(subCoeff, fxAttDb);

            const float threshLin = fmaxf(db2lin(fSmDynThresh), 1.0e-5f);
            const float over      = fmaxf(fBassEnv / threshLin, 1.0f);
            const float dynFactor = fmaxf(0.15f, powf(over, -fSmDynRatio));
            const float shelfMul  = fmaxf(0.0f, db2lin(fSmBassGainDb) - 1.0f);
            const float harmGain  = fSmHarmMix * dynFactor;
            const float shelfGain = shelfMul * dynFactor;
            const float harmDrive = fSmHarmDrive;
            const float totalGain = db2lin(fSmOutGainDb) * fSmVolLin;
            const float btGain    = fSmBtMix;
            const float auxGain   = fSmAuxMix;
            const float hpfWet    = fSmMicHpf;
            const float hpfDry    = 1.0f - hpfWet;
            const float echoWet   = fSmEchoMix;
            const bool  echoOn    = (echoWet > 1.0e-4f || fEchoMix >= 0.5f);
            const float bp        = fSmBypass;
            const float wet       = 1.0f - bp;

            if (!echoOn && fEchoDirty) {
                clearEchoState();
            }

            int delayHalf = static_cast<int>(fEchoMs * 0.0005f * fs + 0.5f);
            if (delayHalf < 1) delayHalf = 1;
            if (delayHalf >= kEchoBufSize) delayHalf = kEchoBufSize - 1;

            const bool btActive = hasBt && (btGain > 1.0e-5f);
            float blkPeakL = 0.0f, blkPeakR = 0.0f;
            float blkMid = 0.0f, blkHigh = 0.0f;

            for (int j = 0; j < n; ++j) {
                const int i = offset + j;
                const float rawBtL  = hasBt ? btL[i] : 0.0f;
                const float rawBtR  = hasBt ? btR[i] : 0.0f;
                const float rawAuxL = hasAux ? auxL[i] : 0.0f;
                const float rawAuxR = hasAux ? auxR[i] : 0.0f;

                float musicL = 0.0f;
                float musicR = 0.0f;
                if (btActive) {
                    const float mainL = fSubL.process(rawBtL);
                    const float mainR = fSubR.process(rawBtR);

                    const float bass = fBassLP.process(0.5f * (mainL + mainR));
                    const float rect = fabsf(bass);
                    if (rect > fBassEnv) {
                        fBassEnv = fBassAttCoeff * fBassEnv + (1.0f - fBassAttCoeff) * rect;
                    } else {
                        fBassEnv = fBassRelCoeff * fBassEnv + (1.0f - fBassRelCoeff) * rect;
                    }

                    const float d         = bass * harmDrive;
                    const float ad        = fabsf(d);
                    const float rawHarm   = fastTanh(d) + 0.45f * (ad / (1.0f + ad));
                    const float cleanHarm = fHarmLP.process(fHarmHP.process(rawHarm));
                    const float bassAdd   = shelfGain * bass + cleanHarm * harmGain;

                    float eqL = mainL + bassAdd;
                    float eqR = mainR + bassAdd;
                    if (fEqMode != 0U) {
                        fUserPeq.processSample(eqL, eqR);
                        eqL = fComfortL.process(eqL);
                        eqR = fComfortR.process(eqR);
                    } else {
                        eqL = fComfortL.process(fEqTrebleL.process(fEqMidL.process(fEqBassL.process(eqL))));
                        eqR = fComfortR.process(fEqTrebleR.process(fEqMidR.process(fEqBassR.process(eqR))));
                    }
                    musicFx(eqL, eqR);

                    musicL = eqL * btGain;
                    musicR = eqR * btGain;
                } else {
                    fBassEnv *= fBassRelCoeff;
                }

                // AUX/Mic branch: bypasses Dynamic Bass Boost & music EQ/Comfort
                const float hpfL = fMicHpfL.process(rawAuxL);
                const float hpfR = fMicHpfR.process(rawAuxR);
                float vocL = hpfL * hpfWet + rawAuxL * hpfDry;
                float vocR = hpfR * hpfWet + rawAuxR * hpfDry;

                if (echoOn) {
                    fEchoDirty = true;
                    const float dryMono = 0.5f * (vocL + vocR);
                    fEchoInLp = fEchoInLpCoeff * fEchoInLp + (1.0f - fEchoInLpCoeff) * dryMono;

                    float echoRaw = 0.0f;
                    if (fEchoPhase == 0U) {
                        int readIdx = fEchoWriteIdx - delayHalf;
                        if (readIdx < 0) readIdx += kEchoBufSize;
                        const float delayed = static_cast<float>(fEchoBuf[readIdx]) * (1.0f / 32767.0f);
                        const float fb = softCeil(fEchoInLp + delayed * 0.36f);
                        float q = fb * 32767.0f;
                        if (q > 32767.0f) q = 32767.0f;
                        if (q < -32767.0f) q = -32767.0f;
                        fEchoBuf[fEchoWriteIdx] = static_cast<int16_t>(q);
                        if (++fEchoWriteIdx >= kEchoBufSize) fEchoWriteIdx = 0;

                        fEchoPrevOut = fEchoCurOut;
                        fEchoCurOut  = delayed;
                        echoRaw = 0.5f * (fEchoPrevOut + fEchoCurOut);
                    } else {
                        echoRaw = fEchoCurOut;
                    }
                    fEchoPhase ^= 1U;
                    fEchoOutLp = fEchoOutLpCoeff * fEchoOutLp + (1.0f - fEchoOutLpCoeff) * echoRaw;

                    const float echoAdd = fEchoOutLp * echoWet;
                    vocL += echoAdd;
                    vocR += echoAdd;
                }

                const float micL = vocL * auxGain;
                const float micR = vocR * auxGain;

                float sumL = musicL + micL;
                float sumR = musicR + micR;
                if (fCalEnabled) {
                    fCalPeq.processSample(sumL, sumR);
                }

                const float mixL = sumL * totalGain;
                const float mixR = sumR * totalGain;

                const float peak = fmaxf(fabsf(mixL), fabsf(mixR));
                if (peak > fLimEnv) {
                    fLimEnv = fLimAttCoeff * fLimEnv + (1.0f - fLimAttCoeff) * peak;
                } else {
                    fLimEnv = fLimRelCoeff * fLimEnv + (1.0f - fLimRelCoeff) * peak;
                }
                const float limGain = (fLimEnv > kCeil) ? (kCeil / fLimEnv) : 1.0f;

                const float procL = softCeil(mixL * limGain);
                const float procR = softCeil(mixR * limGain);

                float finL = procL;
                float finR = procR;
                if (bp > 1.0e-5f) {
                    const float rawSumL = softCeil(rawBtL * btGain + rawAuxL * auxGain);
                    const float rawSumR = softCeil(rawBtR * btGain + rawAuxR * auxGain);
                    finL = procL * wet + rawSumL * bp;
                    finR = procR * wet + rawSumR * bp;
                }
                outputStage(finL, finR);
                outL[i] = finL;
                outR[i] = finR;

                const float aL = fabsf(outL[i]);
                const float aR = fabsf(outR[i]);
                if (aL > blkPeakL) blkPeakL = aL;
                if (aR > blkPeakR) blkPeakR = aR;
                const float mono = 0.5f * (outL[i] + outR[i]);
                const float highVal = fabsf(mono - fLedPrevMono);
                fLedPrevMono = mono;
                if (fabsf(mono) > blkMid) blkMid = fabsf(mono);
                if (highVal > blkHigh) blkHigh = highVal;
            }

            fLedMidEnv = (blkMid > fLedMidEnv) ? (0.45f * blkMid + 0.55f * fLedMidEnv) : (0.12f * blkMid + 0.88f * fLedMidEnv);
            fLedHighEnv = (blkHigh > fLedHighEnv) ? (0.45f * blkHigh + 0.55f * fLedHighEnv) : (0.12f * blkHigh + 0.88f * fLedHighEnv);
            const float limRed = (fLimEnv > kCeil) ? fminf(1.0f, (fLimEnv - kCeil) * 3.0f) : 0.0f;
            publishLedMetrics(fBassEnv * 1.35f, fLedMidEnv * 1.2f, fLedHighEnv * 1.6f,
                              fmaxf(blkPeakL, blkPeakR), blkPeakL, blkPeakR, limRed);

            offset += n;
        }
    }

    /**
     * @brief Zero-allocation int16 stereo interleaved wrapper around processMix().
     */
    void processMixInt16(int frames,
                         const int16_t* bt_interleaved,
                         const int16_t* aux_interleaved,
                         int16_t* out_interleaved) {
        if (frames <= 0 || !out_interleaved) return;

        constexpr int kChunk = 64;
        constexpr float kInv32768 = 1.0f / 32768.0f;
        float btL[kChunk], btR[kChunk];
        float auxL[kChunk], auxR[kChunk];
        float outL[kChunk], outR[kChunk];

        int pos = 0;
        while (pos < frames) {
            const int n = std::min(kChunk, frames - pos);
            if (bt_interleaved) {
                for (int i = 0; i < n; ++i) {
                    const int idx = (pos + i) * 2;
                    btL[i] = static_cast<float>(bt_interleaved[idx]) * kInv32768;
                    btR[i] = static_cast<float>(bt_interleaved[idx + 1]) * kInv32768;
                }
            }
            if (aux_interleaved) {
                for (int i = 0; i < n; ++i) {
                    const int idx = (pos + i) * 2;
                    auxL[i] = static_cast<float>(aux_interleaved[idx]) * kInv32768;
                    auxR[i] = static_cast<float>(aux_interleaved[idx + 1]) * kInv32768;
                }
            }

            processMix(n,
                       bt_interleaved ? btL : nullptr,
                       bt_interleaved ? btR : nullptr,
                       aux_interleaved ? auxL : nullptr,
                       aux_interleaved ? auxR : nullptr,
                       outL, outR);

            for (int i = 0; i < n; ++i) {
                const int idx = (pos + i) * 2;
                float l = outL[i] * 32767.0f;
                float r = outR[i] * 32767.0f;
                if (l > 32767.0f) l = 32767.0f;
                if (l < -32767.0f) l = -32767.0f;
                if (r > 32767.0f) r = 32767.0f;
                if (r < -32767.0f) r = -32767.0f;
                out_interleaved[idx]     = static_cast<int16_t>(l);
                out_interleaved[idx + 1] = static_cast<int16_t>(r);
            }
            pos += n;
        }
    }

    a2dp_dsp::LedAudioMetrics ledMetrics() const {
        const uint32_t b = fLedBandPacked.load(std::memory_order_relaxed);
        const uint32_t s = fLedStereoPacked.load(std::memory_order_relaxed);
        a2dp_dsp::LedAudioMetrics m;
        m.bass     = static_cast<uint8_t>(b & 0xFFU);
        m.mid      = static_cast<uint8_t>((b >> 8) & 0xFFU);
        m.high     = static_cast<uint8_t>((b >> 16) & 0xFFU);
        m.peak     = static_cast<uint8_t>((b >> 24) & 0xFFU);
        m.peak_l   = static_cast<uint8_t>(s & 0xFFU);
        m.peak_r   = static_cast<uint8_t>((s >> 8) & 0xFFU);
        m.limiting = static_cast<uint8_t>((s >> 16) & 0xFFU);
        m.seq      = static_cast<uint8_t>((s >> 24) & 0xFFU);
        return m;
    }

private:
    struct Biquad {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        void reset() {
            z1 = 0.0f;
            z2 = 0.0f;
        }

        void setBypass() {
            b0 = 1.0f; b1 = 0.0f; b2 = 0.0f;
            a1 = 0.0f; a2 = 0.0f;
        }

        inline float process(float in) {
            const float out = in * b0 + z1;
            z1 = in * b1 + z2 - a1 * out;
            z2 = in * b2 - a2 * out;
            return out;
        }

        void setButterworthLPF(float fs, float fc) {
            const float clampedFc = fminf(fmaxf(fc, 5.0f), 0.45f * fs);
            const float w0 = 2.0f * static_cast<float>(M_PI) * clampedFc / fs;
            const float cosw0 = cosf(w0);
            const float alpha = sinf(w0) * 0.70710678f;
            const float invA0 = 1.0f / (1.0f + alpha);
            b0 = (1.0f - cosw0) * 0.5f * invA0;
            b1 = (1.0f - cosw0) * invA0;
            b2 = b0;
            a1 = (-2.0f * cosw0) * invA0;
            a2 = (1.0f - alpha) * invA0;
        }

        void setButterworthHPF(float fs, float fc) {
            const float clampedFc = fminf(fmaxf(fc, 5.0f), 0.45f * fs);
            const float w0 = 2.0f * static_cast<float>(M_PI) * clampedFc / fs;
            const float cosw0 = cosf(w0);
            const float alpha = sinf(w0) * 0.70710678f;
            const float invA0 = 1.0f / (1.0f + alpha);
            b0 = (1.0f + cosw0) * 0.5f * invA0;
            b1 = -(1.0f + cosw0) * invA0;
            b2 = b0;
            a1 = (-2.0f * cosw0) * invA0;
            a2 = (1.0f - alpha) * invA0;
        }

        void setLowShelf(float fs, float fc, float gainDb, float Q = 0.70710678f) {
            if (fabsf(gainDb) < 0.01f) { setBypass(); return; }
            const float clampedFc = fminf(fmaxf(fc, 10.0f), 0.45f * fs);
            const float A = powf(10.0f, gainDb * 0.025f);
            const float w0 = 2.0f * static_cast<float>(M_PI) * clampedFc / fs;
            const float cosw0 = cosf(w0);
            const float alpha = sinf(w0) / (2.0f * Q);
            const float twoSqrtAAlpha = 2.0f * sqrtf(A) * alpha;
            const float invA0 = 1.0f / ((A + 1.0f) + (A - 1.0f) * cosw0 + twoSqrtAAlpha);
            b0 = (A * ((A + 1.0f) - (A - 1.0f) * cosw0 + twoSqrtAAlpha)) * invA0;
            b1 = (2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosw0)) * invA0;
            b2 = (A * ((A + 1.0f) - (A - 1.0f) * cosw0 - twoSqrtAAlpha)) * invA0;
            a1 = (-2.0f * ((A - 1.0f) + (A + 1.0f) * cosw0)) * invA0;
            a2 = ((A + 1.0f) + (A - 1.0f) * cosw0 - twoSqrtAAlpha) * invA0;
        }

        void setHighShelf(float fs, float fc, float gainDb, float Q = 0.70710678f) {
            if (fabsf(gainDb) < 0.01f) { setBypass(); return; }
            const float clampedFc = fminf(fmaxf(fc, 10.0f), 0.45f * fs);
            const float A = powf(10.0f, gainDb * 0.025f);
            const float w0 = 2.0f * static_cast<float>(M_PI) * clampedFc / fs;
            const float cosw0 = cosf(w0);
            const float alpha = sinf(w0) / (2.0f * Q);
            const float twoSqrtAAlpha = 2.0f * sqrtf(A) * alpha;
            const float invA0 = 1.0f / ((A + 1.0f) - (A - 1.0f) * cosw0 + twoSqrtAAlpha);
            b0 = (A * ((A + 1.0f) + (A - 1.0f) * cosw0 + twoSqrtAAlpha)) * invA0;
            b1 = (-2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosw0)) * invA0;
            b2 = (A * ((A + 1.0f) + (A - 1.0f) * cosw0 - twoSqrtAAlpha)) * invA0;
            a1 = (2.0f * ((A - 1.0f) - (A + 1.0f) * cosw0)) * invA0;
            a2 = ((A + 1.0f) - (A - 1.0f) * cosw0 - twoSqrtAAlpha) * invA0;
        }

        void setPeakingEQ(float fs, float fc, float gainDb, float Q) {
            if (fabsf(gainDb) < 0.01f) { setBypass(); return; }
            const float clampedFc = fminf(fmaxf(fc, 10.0f), 0.45f * fs);
            const float A = powf(10.0f, gainDb * 0.025f);
            const float w0 = 2.0f * static_cast<float>(M_PI) * clampedFc / fs;
            const float cosw0 = cosf(w0);
            const float alpha = sinf(w0) / (2.0f * Q);
            const float invA0 = 1.0f / (1.0f + alpha / A);
            b0 = (1.0f + alpha * A) * invA0;
            b1 = (-2.0f * cosw0) * invA0;
            b2 = (1.0f - alpha * A) * invA0;
            a1 = b1;
            a2 = (1.0f - alpha / A) * invA0;
        }

        void setPeakingEQDouble(double fs, double fc, double gainDb, double Q) {
            if (std::fabs(gainDb) < 0.05) { setBypass(); return; }
            const double clampedFc = std::fmin(std::fmax(fc, 20.0), 0.45 * fs);
            const double clampedQ  = std::fmin(std::fmax(Q, 0.2), 15.0);
            const double A = std::pow(10.0, gainDb * 0.025);
            const double w0 = 2.0 * M_PI * clampedFc / fs;
            const double cosw0 = std::cos(w0);
            const double alpha = std::sin(w0) / (2.0 * clampedQ);
            const double invA0 = 1.0 / (1.0 + alpha / A);
            b0 = static_cast<float>((1.0 + alpha * A) * invA0);
            b1 = static_cast<float>((-2.0 * cosw0) * invA0);
            b2 = static_cast<float>((1.0 - alpha * A) * invA0);
            a1 = b1;
            a2 = static_cast<float>((1.0 - alpha / A) * invA0);
        }

        void setLowShelfDouble(double fs, double fc, double gainDb, double Q) {
            if (std::fabs(gainDb) < 0.05) { setBypass(); return; }
            const double clampedFc = std::fmin(std::fmax(fc, 20.0), 0.45 * fs);
            const double clampedQ  = std::fmin(std::fmax(Q, 0.2), 15.0);
            const double A = std::pow(10.0, gainDb * 0.025);
            const double w0 = 2.0 * M_PI * clampedFc / fs;
            const double cosw0 = std::cos(w0);
            const double alpha = std::sin(w0) / (2.0 * clampedQ);
            const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
            const double invA0 = 1.0 / ((A + 1.0) + (A - 1.0) * cosw0 + twoSqrtAAlpha);
            b0 = static_cast<float>((A * ((A + 1.0) - (A - 1.0) * cosw0 + twoSqrtAAlpha)) * invA0);
            b1 = static_cast<float>((2.0 * A * ((A - 1.0) - (A + 1.0) * cosw0)) * invA0);
            b2 = static_cast<float>((A * ((A + 1.0) - (A - 1.0) * cosw0 - twoSqrtAAlpha)) * invA0);
            a1 = static_cast<float>((-2.0 * ((A - 1.0) + (A + 1.0) * cosw0)) * invA0);
            a2 = static_cast<float>(((A + 1.0) + (A - 1.0) * cosw0 - twoSqrtAAlpha) * invA0);
        }

        void setHighShelfDouble(double fs, double fc, double gainDb, double Q) {
            if (std::fabs(gainDb) < 0.05) { setBypass(); return; }
            const double clampedFc = std::fmin(std::fmax(fc, 20.0), 0.45 * fs);
            const double clampedQ  = std::fmin(std::fmax(Q, 0.2), 15.0);
            const double A = std::pow(10.0, gainDb * 0.025);
            const double w0 = 2.0 * M_PI * clampedFc / fs;
            const double cosw0 = std::cos(w0);
            const double alpha = std::sin(w0) / (2.0 * clampedQ);
            const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;
            const double invA0 = 1.0 / ((A + 1.0) - (A - 1.0) * cosw0 + twoSqrtAAlpha);
            b0 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * cosw0 + twoSqrtAAlpha)) * invA0);
            b1 = static_cast<float>((-2.0 * A * ((A - 1.0) + (A + 1.0) * cosw0)) * invA0);
            b2 = static_cast<float>((A * ((A + 1.0) + (A - 1.0) * cosw0 - twoSqrtAAlpha)) * invA0);
            a1 = static_cast<float>((2.0 * ((A - 1.0) - (A + 1.0) * cosw0)) * invA0);
            a2 = static_cast<float>(((A + 1.0) - (A - 1.0) * cosw0 - twoSqrtAAlpha) * invA0);
        }
    };

    struct StereoPeqBank {
        a2dp_dsp::PeqBandConfig cfg[a2dp_dsp::kPeqBandCount] = {};
        Biquad L[a2dp_dsp::kPeqBandCount];
        Biquad R[a2dp_dsp::kPeqBandCount];
        uint8_t activeIdx[a2dp_dsp::kPeqBandCount] = {};
        int activeCount = 0;

        void resetStates() {
            for (size_t i = 0; i < a2dp_dsp::kPeqBandCount; ++i) {
                L[i].reset();
                R[i].reset();
            }
        }

        void rebuildActive() {
            activeCount = 0;
            for (size_t i = 0; i < a2dp_dsp::kPeqBandCount; ++i) {
                if (cfg[i].enabled != 0U && fabsf(cfg[i].gain_db) >= 0.05f) {
                    activeIdx[activeCount++] = static_cast<uint8_t>(i);
                }
            }
        }

        void updateBand(size_t i, float fs) {
            if (i >= a2dp_dsp::kPeqBandCount) return;
            const auto& c = cfg[i];
            if (c.enabled == 0U || fabsf(c.gain_db) < 0.05f) {
                L[i].setBypass();
                R[i].setBypass();
            } else {
                const auto t = static_cast<a2dp_dsp::PeqFilterType>(c.type);
                if (t == a2dp_dsp::PeqFilterType::LowShelf) {
                    L[i].setLowShelfDouble(fs, c.freq_hz, c.gain_db, c.q);
                    R[i].setLowShelfDouble(fs, c.freq_hz, c.gain_db, c.q);
                } else if (t == a2dp_dsp::PeqFilterType::HighShelf) {
                    L[i].setHighShelfDouble(fs, c.freq_hz, c.gain_db, c.q);
                    R[i].setHighShelfDouble(fs, c.freq_hz, c.gain_db, c.q);
                } else {
                    L[i].setPeakingEQDouble(fs, c.freq_hz, c.gain_db, c.q);
                    R[i].setPeakingEQDouble(fs, c.freq_hz, c.gain_db, c.q);
                }
            }
            rebuildActive();
        }

        void updateAll(float fs) {
            for (size_t i = 0; i < a2dp_dsp::kPeqBandCount; ++i) {
                updateBand(i, fs);
            }
        }

        inline void processSample(float& sL, float& sR) {
            for (int k = 0; k < activeCount; ++k) {
                const uint8_t idx = activeIdx[k];
                sL = L[idx].process(sL);
                sR = R[idx].process(sR);
            }
        }
    };

    static inline float db2lin(float db) {
        return powf(10.0f, db * 0.05f);
    }

    static inline float volPctToLin(float pct) {
        if (pct <= 0.5f) return 0.0f;
        if (pct >= 100.0f) return 1.0f;
        return powf(pct * 0.01f, 2.5f);
    }

    static inline float smoothStep(float cur, float target, float coeff, float eps) {
        if (fabsf(cur - target) <= eps) return target;
        return coeff * cur + (1.0f - coeff) * target;
    }

    static inline float fastTanh(float x) {
        if (x >= 3.0f) return 1.0f;
        if (x <= -3.0f) return -1.0f;
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    static inline float softCeil(float x) {
        const float ax = fabsf(x);
        if (ax <= 0.90f) return x;
        const float s = (x >= 0.0f) ? 1.0f : -1.0f;
        return s * (0.90f + 0.10f * fastTanh((ax - 0.90f) / 0.10f));
    }

    void updateFilterCoefficients() {
        const float fs = static_cast<float>(fSampleRate);
        if (fSubFreq != fCachedSubFreq) {
            fCachedSubFreq = fSubFreq;
            fSubL.setButterworthHPF(fs, fSubFreq);
            fSubR.setButterworthHPF(fs, fSubFreq);
        }
        if (fBassFreq != fCachedBassFreq) {
            fCachedBassFreq = fBassFreq;
            fBassLP.setButterworthLPF(fs, fBassFreq);
        }
        if (fHarmLo != fCachedHarmLo) {
            fCachedHarmLo = fHarmLo;
            fHarmHP.setButterworthHPF(fs, fHarmLo);
        }
        if (fHarmHi != fCachedHarmHi) {
            fCachedHarmHi = fHarmHi;
            fHarmLP.setButterworthLPF(fs, fHarmHi);
        }
        if (fAttMs != fCachedAttMs) {
            fCachedAttMs = fAttMs;
            const float attSec = fmaxf(fAttMs, 0.2f) * 0.001f;
            fBassAttCoeff = expf(-1.0f / (attSec * fs));
        }
        if (fRelMs != fCachedRelMs) {
            fCachedRelMs = fRelMs;
            const float relSec = fmaxf(fRelMs, 1.0f) * 0.001f;
            fBassRelCoeff = expf(-1.0f / (relSec * fs));
        }
        updateOutputStage();
    }

    void updateOutputStage() {
        const float fs = static_cast<float>(fSampleRate);
        if (fXoFreq != fCachedXoFreq) {
            fCachedXoFreq = fXoFreq;
            // Linkwitz-Riley 24 dB/oct = two cascaded 2nd-order Butterworth sections
            fXoHp1.setButterworthHPF(fs, fXoFreq);
            fXoHp2.setButterworthHPF(fs, fXoFreq);
            fXoLp1.setButterworthLPF(fs, fXoFreq);
            fXoLp2.setButterworthLPF(fs, fXoFreq);
        }
        if (fXoDelay != fCachedXoDelay) {
            fCachedXoDelay = fXoDelay;
            const int n = static_cast<int>(lroundf(fXoDelay * 0.001f * fs));
            fXoDelaySmp = std::max(-(kXoBufSize - 1), std::min(kXoBufSize - 1, n));
            // 2 KB only once an alignment delay is set: RAM is tight on boards without PSRAM
            if (fXoDelaySmp != 0 && fXoBuf == nullptr) {
                fXoBuf = static_cast<float*>(std::calloc(kXoBufSize, sizeof(float)));
            }
            if (fXoBuf == nullptr) fXoDelaySmp = 0;
            else std::memset(fXoBuf, 0, kXoBufSize * sizeof(float));
        }
    }

    /// Crossover + alignment delay, after the limiter. Applied even in bypass.
    /// L = highs (high-pass), R = lows (low-pass); xo_delay > 0 delays L, < 0 delays R.
#if A2DP_DSP_ENABLE_LINE_OUT
    int16_t* fLineOut = nullptr;
    size_t fLineOutCapacity = 0;
    size_t fLineOutFrames = 0;
#endif

    inline void outputStage(float& l, float& r) {
#if A2DP_DSP_ENABLE_LINE_OUT
        if (fLineOut && fLineOutFrames < fLineOutCapacity) {
            const float m = fminf(1.0f, fmaxf(-1.0f, 0.5f * (l + r)));
            const int16_t pcm = static_cast<int16_t>(m * 32767.0f);
            fLineOut[2 * fLineOutFrames] = pcm;
            fLineOut[2 * fLineOutFrames + 1] = pcm;
            ++fLineOutFrames;
        }
#endif
        if (fXover < 0.5f) return;
        const float m = 0.5f * (l + r);
        l = fminf(fmaxf(fXoHp2.process(fXoHp1.process(m)), -1.0f), 1.0f);
        r = fminf(fmaxf(fXoLp2.process(fXoLp1.process(m)), -1.0f), 1.0f);
        if (fXoDelaySmp != 0) {
            float& d = (fXoDelaySmp > 0) ? l : r;
            fXoBuf[fXoIdx] = d;
            int rd = fXoIdx - std::abs(fXoDelaySmp);
            if (rd < 0) rd += kXoBufSize;
            d = fXoBuf[rd];
            if (++fXoIdx >= kXoBufSize) fXoIdx = 0;
        }
    }

    float widthTarget() const {
        return fminf(fmaxf(fWidth * 0.01f, 0.0f), 2.0f);
    }

    /// Per sub-block: smoothed FX targets, loudness shelves and night-mode gain.
    /// attDb = how far below full volume the signal reaching the DSP already is.
    void prepareFx(float subCoeff, float attDb) {
        const float fs = static_cast<float>(fSampleRate);
        fSmWidth = smoothStep(fSmWidth, widthTarget(), subCoeff, 1e-4f);
        fSmVoice = smoothStep(fSmVoice, (fVoice >= 0.5f) ? 1.0f : 0.0f, subCoeff, 1e-4f);
        fSmNight = smoothStep(fSmNight, (fNight >= 0.5f) ? 1.0f : 0.0f, subCoeff, 1e-4f);

        // Loudness (ISO 226 trend): +0.3 dB bass and +0.1 dB treble per dB below full volume
        const bool loud = fLoudness >= 0.5f;
        fSmLoudBass   = smoothStep(fSmLoudBass,   loud ? fminf(10.0f, 0.30f * attDb) : 0.0f, subCoeff, 1e-2f);
        fSmLoudTreble = smoothStep(fSmLoudTreble, loud ? fminf(4.0f,  0.10f * attDb) : 0.0f, subCoeff, 1e-2f);
        if (fSmLoudBass != fCachedLoudBass) {
            fCachedLoudBass = fSmLoudBass;
            fLoudBL.setLowShelf(fs, 100.0f, fSmLoudBass);
            fLoudBR.setLowShelf(fs, 100.0f, fSmLoudBass);
        }
        if (fSmLoudTreble != fCachedLoudTreble) {
            fCachedLoudTreble = fSmLoudTreble;
            fLoudTL.setHighShelf(fs, 10000.0f, fSmLoudTreble);
            fLoudTR.setHighShelf(fs, 10000.0f, fSmLoudTreble);
        }

        // Night mode: 3:1 above -24 dBFS of the pre-volume level, +6 dB make-up
        float grDb = 0.0f;
        if (fSmNight > 0.0f) {
            const float over = 20.0f * log10f(fmaxf(fNightEnv, 1.0e-6f)) + attDb - kNightThreshDb;
            if (over > 0.0f) grDb = -over * (1.0f - 1.0f / kNightRatio);
        }
        fNightTarget = db2lin(fSmNight * (grDb + kNightMakeupDb));
    }

    /// Listening FX on the music path: mid/side (voice, width), loudness, night mode.
    inline void musicFx(float& l, float& r) {
        if (fSmVoice > 0.0f || fSmWidth != 1.0f) {
            float m = 0.5f * (l + r);
            float s = 0.5f * (l - r);
            if (fSmVoice > 0.0f) {
                m += fSmVoice * (fVoiceEq.process(m) - m);
                s *= 1.0f - 0.3f * fSmVoice;
            }
            // Widening only lifts the sides above 200 Hz; below 100 % it narrows down to mono
            s = (fSmWidth > 1.0f) ? s + (fSmWidth - 1.0f) * fWidthHp.process(s) : s * fSmWidth;
            l = m + s;
            r = m - s;
        }
        if (fSmLoudBass > 0.0f || fSmLoudTreble > 0.0f) {
            l = fLoudTL.process(fLoudBL.process(l));
            r = fLoudTR.process(fLoudBR.process(r));
        }
        if (fSmNight > 0.0f) {
            const float pk = fmaxf(fabsf(l), fabsf(r));
            const float c = (pk > fNightEnv) ? fNightAttCoeff : fNightRelCoeff;
            fNightEnv = c * fNightEnv + (1.0f - c) * pk;
            fNightGain += (fNightTarget - fNightGain) * fNightSlew;
            l *= fNightGain;
            r *= fNightGain;
        }
    }

    void updateEqCoefficients() {
        const float fs = static_cast<float>(fSampleRate);
        if (fSmEqBass != fCachedEqBass) {
            fCachedEqBass = fSmEqBass;
            fEqBassL.setLowShelf(fs, 120.0f, fSmEqBass);
            fEqBassR.setLowShelf(fs, 120.0f, fSmEqBass);
        }
        if (fSmEqMid != fCachedEqMid) {
            fCachedEqMid = fSmEqMid;
            fEqMidL.setPeakingEQ(fs, 1000.0f, fSmEqMid, 0.85f);
            fEqMidR.setPeakingEQ(fs, 1000.0f, fSmEqMid, 0.85f);
        }
        if (fSmEqTreble != fCachedEqTreble) {
            fCachedEqTreble = fSmEqTreble;
            fEqTrebleL.setHighShelf(fs, 6500.0f, fSmEqTreble);
            fEqTrebleR.setHighShelf(fs, 6500.0f, fSmEqTreble);
        }
        if (fSmComfortCut != fCachedComfortCut || fSmComfortFreq != fCachedComfortFreq) {
            fCachedComfortCut = fSmComfortCut;
            fCachedComfortFreq = fSmComfortFreq;
            fComfortL.setPeakingEQ(fs, fSmComfortFreq, fSmComfortCut, 1.4f);
            fComfortR.setPeakingEQ(fs, fSmComfortFreq, fSmComfortCut, 1.4f);
        }
    }

    void clearEchoState() {
        std::memset(fEchoBuf, 0, sizeof(fEchoBuf));
        fEchoWriteIdx = 0;
        fEchoPhase    = 0;
        fEchoDirty    = false;
        fEchoInLp     = 0.0f;
        fEchoOutLp    = 0.0f;
        fEchoPrevOut  = 0.0f;
        fEchoCurOut   = 0.0f;
    }

    static inline uint8_t toU8Norm(float v) {
        if (v <= 0.0f) return 0U;
        if (v >= 1.0f) return 255U;
        return static_cast<uint8_t>(v * 255.0f + 0.5f);
    }

    void publishLedMetrics(float bass, float mid, float high,
                           float peak, float peakL, float peakR, float limRed) {
        const uint8_t seq = ++fLedSeq;
        const uint32_t band = static_cast<uint32_t>(toU8Norm(bass)) |
                              (static_cast<uint32_t>(toU8Norm(mid)) << 8) |
                              (static_cast<uint32_t>(toU8Norm(high)) << 16) |
                              (static_cast<uint32_t>(toU8Norm(peak)) << 24);
        const uint32_t stereo = static_cast<uint32_t>(toU8Norm(peakL)) |
                                (static_cast<uint32_t>(toU8Norm(peakR)) << 8) |
                                (static_cast<uint32_t>(toU8Norm(limRed)) << 16) |
                                (static_cast<uint32_t>(seq) << 24);
        fLedBandPacked.store(band, std::memory_order_relaxed);
        fLedStereoPacked.store(stereo, std::memory_order_relaxed);
    }

    int fSampleRate = 44100;

    // Faust UI zones (32 parameters)
    FAUSTFLOAT fBypass      = 0.0f;
    FAUSTFLOAT fSubFreq     = 48.0f;
    FAUSTFLOAT fBassFreq    = 95.0f;
    FAUSTFLOAT fBassGainDb  = 6.0f;
    FAUSTFLOAT fHarmDrive   = 2.5f;
    FAUSTFLOAT fHarmMix     = 0.35f;
    FAUSTFLOAT fHarmLo      = 100.0f;
    FAUSTFLOAT fHarmHi      = 240.0f;
    FAUSTFLOAT fDynThresh   = -18.0f;
    FAUSTFLOAT fDynRatio    = 0.75f;
    FAUSTFLOAT fAttMs       = 6.0f;
    FAUSTFLOAT fRelMs       = 140.0f;
    FAUSTFLOAT fOutGainDb   = -1.5f;
    FAUSTFLOAT fEqBassDb    = 0.0f;
    FAUSTFLOAT fEqMidDb     = 0.0f;
    FAUSTFLOAT fEqTrebleDb  = 0.0f;
    FAUSTFLOAT fComfort     = 0.0f;
    FAUSTFLOAT fComfortDb   = 4.0f;
    FAUSTFLOAT fComfortFreq = 3500.0f;
    FAUSTFLOAT fMasterVol   = 80.0f;
    FAUSTFLOAT fBtMix       = 100.0f;
    FAUSTFLOAT fAuxMix      = 100.0f;
    FAUSTFLOAT fMicHpf      = 1.0f;
    FAUSTFLOAT fEchoMix     = 0.0f;
    FAUSTFLOAT fEchoMs      = 160.0f;
    FAUSTFLOAT fLoudness    = 0.0f;
    FAUSTFLOAT fNight       = 0.0f;
    FAUSTFLOAT fVoice       = 0.0f;
    FAUSTFLOAT fWidth       = 100.0f;
    FAUSTFLOAT fXover       = 0.0f;
    FAUSTFLOAT fXoFreq      = 2000.0f;
    FAUSTFLOAT fXoDelay     = 0.0f;

    // Listening FX & output stage state
    float fSmWidth      = 1.0f;
    float fSmVoice      = 0.0f;
    float fSmNight      = 0.0f;
    float fSmLoudBass   = 0.0f;
    float fSmLoudTreble = 0.0f;
    float fCachedLoudBass   = -1.0f;
    float fCachedLoudTreble = -1.0f;
    float fCachedXoFreq     = -1.0f;
    float fCachedXoDelay    = 999.0f;
    Biquad fVoiceEq, fWidthHp, fLoudBL, fLoudBR, fLoudTL, fLoudTR;
    Biquad fXoHp1, fXoHp2, fXoLp1, fXoLp2;
    std::atomic<float> fBtAttDb{0.0f};
    bool fInputIsBt = true;
    float fNightEnv      = 0.0f;
    float fNightGain     = 1.0f;
    float fNightTarget   = 1.0f;
    float fNightAttCoeff = 0.995f;
    float fNightRelCoeff = 0.9999f;
    float fNightSlew     = 0.0075f;
    static constexpr float kNightThreshDb = -24.0f;
    static constexpr float kNightRatio    = 3.0f;
    static constexpr float kNightMakeupDb = 6.0f;
    static constexpr int kXoBufSize = 512; // 10 ms max at 48 kHz
    float* fXoBuf = nullptr; // allocated on first non-zero xo_delay
    int fXoIdx = 0;
    int fXoDelaySmp = 0;

    // Smoothed UI states
    float fSmBypass      = 0.0f;
    float fSmBassGainDb  = 6.0f;
    float fSmHarmDrive   = 2.5f;
    float fSmHarmMix     = 0.35f;
    float fSmDynThresh   = -18.0f;
    float fSmDynRatio    = 0.75f;
    float fSmOutGainDb   = -1.5f;
    float fSmVolLin      = 0.572f;
    float fSmEqBass      = 0.0f;
    float fSmEqMid       = 0.0f;
    float fSmEqTreble    = 0.0f;
    float fSmComfortCut  = 0.0f;
    float fSmComfortFreq = 3500.0f;
    float fSmBtMix       = 1.0f;
    float fSmAuxMix      = 1.0f;
    float fSmMicHpf      = 1.0f;
    float fSmEchoMix     = 0.0f;

    // Cached parameters for coefficient updates
    float fCachedSubFreq     = -1.0f;
    float fCachedBassFreq    = -1.0f;
    float fCachedHarmLo      = -1.0f;
    float fCachedHarmHi      = -1.0f;
    float fCachedAttMs       = -1.0f;
    float fCachedRelMs       = -1.0f;
    float fCachedEqBass      = 999.0f;
    float fCachedEqMid       = 999.0f;
    float fCachedEqTreble    = 999.0f;
    float fCachedComfortCut  = 999.0f;
    float fCachedComfortFreq = -1.0f;

    // DSP Filter & Envelope State
    Biquad fSubL, fSubR, fBassLP, fHarmHP, fHarmLP;
    Biquad fEqBassL, fEqBassR, fEqMidL, fEqMidR, fEqTrebleL, fEqTrebleR, fComfortL, fComfortR;
    Biquad fMicHpfL, fMicHpfR;
    StereoPeqBank fUserPeq;
    StereoPeqBank fCalPeq;
    uint8_t fEqMode = 0U;
    bool fCalEnabled = false;
    float fBassEnv = 0.0f;
    float fLimEnv  = 0.0f;

    // Lightweight 2x-decimated (fs/2) mono karaoke echo buffer (12 KB internal SRAM)
    static constexpr int kEchoBufSize = 6144;
    int16_t fEchoBuf[kEchoBufSize] = {};
    int fEchoWriteIdx = 0;
    uint8_t fEchoPhase = 0;
    bool fEchoDirty = false;
    float fEchoInLp = 0.0f;
    float fEchoOutLp = 0.0f;
    float fEchoPrevOut = 0.0f;
    float fEchoCurOut = 0.0f;
    float fEchoInLpCoeff = 0.63f;
    float fEchoOutLpCoeff = 0.53f;

    float fSmoothCoeff  = 0.996f;
    float fBassAttCoeff = 0.996f;
    float fBassRelCoeff = 0.9998f;
    float fLimAttCoeff  = 0.95f;
    float fLimRelCoeff  = 0.9997f;

    std::atomic<uint32_t> fLedBandPacked{0};
    std::atomic<uint32_t> fLedStereoPacked{0};
    float fLedPrevMono = 0.0f;
    float fLedMidEnv   = 0.0f;
    float fLedHighEnv  = 0.0f;
    uint8_t fLedSeq    = 0;
};
