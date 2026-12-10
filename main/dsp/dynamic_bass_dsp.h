#pragma once

// =============================================================================
// DynamicBassDSP - FaustStream-compatible C++ DSP class
// Implements the full topology defined in dsp/dynamic_bass.dsp:
//   1. 2nd-order Butterworth subsonic HPF on stereo main path
//   2. Mono bass extraction LPF + Attack/Release AGC envelope
//   3. Psychoacoustic 2f/3f harmonic synthesis (tanh + soft-rect + bandpass)
//   4. 3-Band Tone Equalizer (Bass 120 Hz, Mid 1000 Hz, Treble 6500 Hz)
//   5. Anti-Fatigue / Comfort Mode (3500 Hz ear-canal resonance dip)
//   6. Perceptual master volume (0..100%) + output trim + stereo limiter
//
// Zero heap allocation inside DSP state; runs natively in internal SRAM on
// ESP32 (Xtensa FPU) and ESP32-S31 (RISC-V FPU) without PSRAM.
// =============================================================================

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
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

    virtual ~DynamicBassDSP() = default;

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

        // Fast bypass path: skip all biquad/nonlinear math when fully bypassed
        if (fBypass >= 0.5f && fSmBypass >= 0.999f) {
            fSmBypass = 1.0f;
            float bpPeakL = 0.0f, bpPeakR = 0.0f;
            for (int i = 0; i < count; ++i) {
                const float l = static_cast<float>(in0[i]);
                const float r = static_cast<float>(in1[i]);
                out0[i] = static_cast<FAUSTFLOAT>(l);
                out1[i] = static_cast<FAUSTFLOAT>(r);
                bpPeakL = fmaxf(bpPeakL, fabsf(l));
                bpPeakR = fmaxf(bpPeakR, fabsf(r));
            }
            const float pk = fmaxf(bpPeakL, bpPeakR);
            publishLedMetrics(pk, pk * 0.5f, 0.0f, pk, bpPeakL, bpPeakR, 0.0f);
            return;
        }

        updateFilterCoefficients();

        const float fs = static_cast<float>(fSampleRate);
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

                const float outSmpL = procL * wet + inL * bp;
                const float outSmpR = procR * wet + inR * bp;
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
                const float l = softCeil(rawBtL * btG + rawAuxL * auxG);
                const float r = softCeil(rawBtR * btG + rawAuxR * auxG);
                outL[i] = l;
                outR[i] = r;
                bpPeakL = fmaxf(bpPeakL, fabsf(l));
                bpPeakR = fmaxf(bpPeakR, fabsf(r));
            }
            const float pk = fmaxf(bpPeakL, bpPeakR);
            publishLedMetrics(pk, pk * 0.5f, 0.0f, pk, bpPeakL, bpPeakR, 0.0f);
            return;
        }

        updateFilterCoefficients();

        const float fs = static_cast<float>(fSampleRate);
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

                if (bp <= 1.0e-5f) {
                    outL[i] = procL;
                    outR[i] = procR;
                } else {
                    const float rawSumL = softCeil(rawBtL * btGain + rawAuxL * auxGain);
                    const float rawSumR = softCeil(rawBtR * btGain + rawAuxR * auxGain);
                    outL[i] = procL * wet + rawSumL * bp;
                    outR[i] = procR * wet + rawSumR * bp;
                }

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

    // Faust UI zones (25 parameters)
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
