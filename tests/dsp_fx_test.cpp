// Host self-check of the listening FX and crossover (main/dsp/dynamic_bass_dsp.h).
// Run from the repo root: g++ -std=c++17 -O1 -I main tests/dsp_fx_test.cpp -o /tmp/dsp_fx_test && /tmp/dsp_fx_test
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string>

struct Meta { virtual void declare(const char*, const char*) {} };
struct UI {
    virtual void openVerticalBox(const char*) {}
    virtual void closeBox() {}
    virtual void addCheckButton(const char*, float*) {}
    virtual void addHorizontalSlider(const char*, float*, float, float, float, float) {}
};
struct dsp {
    virtual ~dsp() = default;
    virtual int getNumInputs() = 0;
    virtual int getNumOutputs() = 0;
    virtual void init(int) = 0;
    virtual void instanceClear() = 0;
    virtual void buildUserInterface(UI*) = 0;
    virtual void compute(int, float**, float**) = 0;
};
#include "dsp/dynamic_bass_dsp.h"

// Collects the zones by label so tests can set parameters like ParameterManager does.
struct ZoneUI : UI {
    std::vector<std::pair<std::string, float*>> z;
    void addCheckButton(const char* n, float* p) override { z.push_back({n, p}); }
    void addHorizontalSlider(const char* n, float* p, float, float, float, float) override { z.push_back({n, p}); }
    float& operator[](const char* n) {
        for (auto& e : z) if (e.first == n) return *e.second;
        assert(!"unknown label");
        static float dummy; return dummy;
    }
};

constexpr int FS = 44100;

struct Rig {
    DynamicBassDSP d;
    ZoneUI ui;
    Rig() { d.init(FS); d.buildUserInterface(&ui); }
    // Runs a stereo signal through compute(), returns output RMS per channel over the 2nd half
    void run(std::vector<float>& l, std::vector<float>& r, std::vector<float>& ol, std::vector<float>& orr) {
        ol.assign(l.size(), 0); orr.assign(l.size(), 0);
        for (size_t off = 0; off < l.size(); off += 256) {
            int n = (int)std::min<size_t>(256, l.size() - off);
            float* in[2] = {l.data() + off, r.data() + off};
            float* out[2] = {ol.data() + off, orr.data() + off};
            d.compute(n, in, out);
        }
    }
};

static std::vector<float> sine(float f, float amp, int n, float phase = 0) {
    std::vector<float> v(n);
    for (int i = 0; i < n; ++i) v[i] = amp * sinf(2 * (float)M_PI * f * i / FS + phase);
    return v;
}
static float rms(const std::vector<float>& v) {
    double s = 0; size_t h = v.size() / 2;
    for (size_t i = h; i < v.size(); ++i) s += (double)v[i] * v[i];
    return (float)std::sqrt(s / (v.size() - h));
}
static float db(float x) { return 20 * log10f(std::max(x, 1e-9f)); }

int main() {
    const int N = FS; // 1 s
    std::vector<float> ol, orr;

    // 1. Defaults: new blocks off -> same output as a DSP that never had them (L/R untouched by FX)
    {
        Rig a; a.ui["bass_gain"] = 0; a.ui["harm_mix"] = 0;
        auto l = sine(1000, 0.25f, N), r = sine(1000, 0.25f, N, 1.0f);
        a.run(l, r, ol, orr);
        // stereo difference preserved (width 100 %), gain = out_gain -1.5 dB * vol 80 % (-4.85 dB)
        float expect = db(0.25f / sqrtf(2)) - 1.5f + 20 * log10f(powf(0.8f, 2.5f));
        printf("1. defaults: L %.2f dB (expect %.2f)\n", db(rms(ol)), expect);
        assert(fabsf(db(rms(ol)) - expect) < 0.3f);
    }
    // 2. Width 0 = mono
    {
        Rig a; a.ui["width"] = 0;
        auto l = sine(1000, 0.25f, N), r = sine(1000, 0.25f, N, 2.0f);
        a.run(l, r, ol, orr);
        float maxdiff = 0;
        for (int i = N / 2; i < N; ++i) maxdiff = std::max(maxdiff, fabsf(ol[i] - orr[i]));
        printf("2. width 0: max |L-R| = %g\n", maxdiff);
        assert(maxdiff < 1e-4f);
    }
    // 3. Crossover 2 kHz: 200 Hz goes to R (lows), 10 kHz to L (highs); also in bypass
    for (int bypass = 0; bypass <= 1; ++bypass) {
        Rig a; a.ui["xover"] = 1; a.ui["xo_freq"] = 2000; a.ui["bypass"] = (float)bypass;
        a.ui["bass_gain"] = 0; a.ui["harm_mix"] = 0;
        auto lo = sine(200, 0.25f, N);
        a.run(lo, lo, ol, orr);
        float sepLo = db(rms(orr)) - db(rms(ol));
        a.d.instanceClear();
        auto hi = sine(10000, 0.25f, N);
        a.run(hi, hi, ol, orr);
        float sepHi = db(rms(ol)) - db(rms(orr));
        printf("3. xover bypass=%d: 200 Hz R-L = %.1f dB, 10 kHz L-R = %.1f dB\n", bypass, sepLo, sepHi);
        assert(sepLo > 60 && sepHi > 60);
    }
    // 4. LR4 sum is flat at the crossover frequency (L+R magnitude ~ input)
    {
        Rig a; a.ui["xover"] = 1; a.ui["xo_freq"] = 1000; a.ui["bypass"] = 1;
        auto s = sine(1000, 0.25f, N);
        a.run(s, s, ol, orr);
        std::vector<float> sum(N);
        for (int i = 0; i < N; ++i) sum[i] = ol[i] + orr[i];
        printf("4. LR4 sum at fc: %.2f dB vs input %.2f dB\n", db(rms(sum)), db(rms(s)));
        assert(fabsf(db(rms(sum)) - db(rms(s))) < 0.2f);
    }
    // 5. Delay +2 ms shifts L (highs) by 88 samples, -2 ms shifts R (lows); the other side is untouched
    {
        auto peaks = [](float delayMs, int& pkL, int& pkR) {
            Rig a; a.ui["xover"] = 1; a.ui["xo_freq"] = 1000; a.ui["bypass"] = 1; a.ui["xo_delay"] = delayMs;
            std::vector<float> imp(4096, 0), o1, o2;
            imp[100] = 0.5f;
            a.run(imp, imp, o1, o2);
            pkL = pkR = 0;
            for (int i = 0; i < 4096; ++i) { if (fabsf(o1[i]) > fabsf(o1[pkL])) pkL = i; if (fabsf(o2[i]) > fabsf(o2[pkR])) pkR = i; }
        };
        int l0, r0, lp, rp, ln, rn;
        peaks(0, l0, r0); peaks(2.0f, lp, rp); peaks(-2.0f, ln, rn);
        printf("5. delay: +2 ms L %d->%d R %d->%d | -2 ms L %d->%d R %d->%d\n", l0, lp, r0, rp, l0, ln, r0, rn);
        assert(lp - l0 == 88 && rp == r0 && rn - r0 == 88 && ln == l0);
    }
    // 6. Loudness: +~9.5 dB at 60 Hz at 10 % phone volume, nothing at 100 %
    {
        for (int pct : {100, 10}) {
            Rig a; a.ui["bass_gain"] = 0; a.ui["harm_mix"] = 0; a.ui["sub_freq"] = 25; a.ui["loudness"] = 1;
            a.d.setBtVolumePct((uint8_t)pct);
            auto s = sine(60, 0.05f, N);
            a.run(s, s, ol, orr);
            Rig b; b.ui["bass_gain"] = 0; b.ui["harm_mix"] = 0; b.ui["sub_freq"] = 25;
            std::vector<float> bl, br;
            b.run(s, s, bl, br);
            float boost = db(rms(ol)) - db(rms(bl));
            printf("6. loudness at %d %%: +%.1f dB at 60 Hz\n", pct, boost);
            assert(pct == 100 ? fabsf(boost) < 0.1f : (boost > 8.0f && boost < 10.5f));
        }
    }
    // 7. Night: loud passage reduced, quiet one raised (pre-volume level, phone at 100 %)
    {
        float loudIn = 0.5f, quietIn = 0.01f;
        Rig a; a.ui["night"] = 1; a.ui["bass_gain"] = 0; a.ui["harm_mix"] = 0;
        Rig b; b.ui["bass_gain"] = 0; b.ui["harm_mix"] = 0;
        std::vector<float> bl, br;
        auto L = sine(1000, loudIn, N);
        a.run(L, L, ol, orr); b.run(L, L, bl, br);
        float gLoud = db(rms(ol)) - db(rms(bl));
        a.d.instanceClear(); b.d.instanceClear();
        auto Q = sine(1000, quietIn, N);
        a.run(Q, Q, ol, orr); b.run(Q, Q, bl, br);
        float gQuiet = db(rms(ol)) - db(rms(bl));
        printf("7. night: loud %.1f dB, quiet %+.1f dB\n", gLoud, gQuiet);
        assert(gLoud < -5 && gQuiet > 5);
    }
    // 8. Chimes through the crossover: a 500 Hz chime never reaches the tweeter channel
    {
        Rig a; a.ui["xover"] = 1; a.ui["xo_freq"] = 2000;
        std::vector<int16_t> pcm(2 * 4410);
        for (int i = 0; i < 4410; ++i) pcm[2 * i] = pcm[2 * i + 1] = (int16_t)(16000 * sinf(2 * (float)M_PI * 500 * i / FS));
#if A2DP_DSP_ENABLE_LINE_OUT
        const auto expected = pcm;
        std::vector<int16_t> line(pcm.size());
        a.d.setLineOutBuffer(line.data(), line.size() / 2);
#endif
        a.d.outputStageInt16(pcm.data(), 4410);
#if A2DP_DSP_ENABLE_LINE_OUT
        assert(a.d.lineOutFrames() == line.size() / 2);
        for (size_t i = 0; i < line.size(); ++i)
            assert(std::abs(int(line[i]) - expected[i]) <= 1);
        a.d.setLineOutBuffer(nullptr, 0);
#endif
        int maxL = 0, maxR = 0;
        for (int i = 2205; i < 4410; ++i) { maxL = std::max(maxL, std::abs((int)pcm[2 * i])); maxR = std::max(maxR, std::abs((int)pcm[2 * i + 1])); }
        printf("8. chime 500 Hz: L (highs) %d, R (lows) %d\n", maxL, maxR);
        assert(maxL < maxR / 10);
    }
    // 9. Width 200 %: 1 kHz side signal doubled, mid untouched
    {
        Rig a; a.ui["width"] = 200; a.ui["bass_gain"] = 0; a.ui["harm_mix"] = 0;
        Rig b; b.ui["bass_gain"] = 0; b.ui["harm_mix"] = 0;
        auto l = sine(1000, 0.1f, N); std::vector<float> r(N); for (int i = 0; i < N; ++i) r[i] = -l[i];
        std::vector<float> bl, br;
        a.run(l, r, ol, orr); b.run(l, r, bl, br);
        float g = db(rms(ol)) - db(rms(bl));
        printf("9. width 200 %%: side +%.1f dB\n", g);
        assert(g > 5.5f && g < 6.3f);
    }
    // 10. Voice: centre +~5 dB at 2.5 kHz, sides -3 dB
    {
        Rig a; a.ui["voice"] = 1; a.ui["bass_gain"] = 0; a.ui["harm_mix"] = 0;
        Rig b; b.ui["bass_gain"] = 0; b.ui["harm_mix"] = 0;
        auto c = sine(2500, 0.05f, N);
        std::vector<float> bl, br;
        a.run(c, c, ol, orr); b.run(c, c, bl, br);
        float gMid = db(rms(ol)) - db(rms(bl));
        a.d.instanceClear(); b.d.instanceClear();
        std::vector<float> neg(N); for (int i = 0; i < N; ++i) neg[i] = -c[i];
        a.run(c, neg, ol, orr); b.run(c, neg, bl, br);
        float gSide = db(rms(ol)) - db(rms(bl));
        printf("10. voice: centre %+.1f dB, sides %+.1f dB\n", gMid, gSide);
        assert(gMid > 4.5f && gMid < 5.5f && gSide > -3.5f && gSide < -2.5f);
    }
    // 11. Karaoke path (processMixInt16) honours the crossover too
    {
        Rig a; a.ui["xover"] = 1; a.ui["xo_freq"] = 2000;
        std::vector<int16_t> bt(2 * 8820), aux(2 * 8820), out(2 * 8820);
        for (int i = 0; i < 8820; ++i) {
            bt[2 * i] = bt[2 * i + 1] = (int16_t)(8000 * sinf(2 * (float)M_PI * 150 * i / FS));
            aux[2 * i] = aux[2 * i + 1] = (int16_t)(8000 * sinf(2 * (float)M_PI * 300 * i / FS));
        }
        a.d.processMixInt16(8820, bt.data(), aux.data(), out.data());
        int maxL = 0, maxR = 0;
        for (int i = 4410; i < 8820; ++i) { maxL = std::max(maxL, std::abs((int)out[2 * i])); maxR = std::max(maxR, std::abs((int)out[2 * i + 1])); }
        printf("11. mix path xover: L (highs) %d, R (lows) %d\n", maxL, maxR);
        assert(maxL < maxR / 30);
    }
    puts("ALL PASS");
}
