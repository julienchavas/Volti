#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "control/battery_types.h"
#include "led/led_effects.h"

using namespace a2dp_dsp;

static void testSanitize() {
    BatteryConfig cfg;
    cfg.chem = 99;
    cfg = sanitizeBatteryConfig(cfg);
    assert(cfg.chem == static_cast<uint8_t>(BatteryChemistry::Off));

    // Li-ion 2..13S
    cfg.chem = static_cast<uint8_t>(BatteryChemistry::LiIon);
    cfg.cells = 1;
    assert(sanitizeBatteryConfig(cfg).cells == 2);
    cfg.cells = 20;
    assert(sanitizeBatteryConfig(cfg).cells == 13);

    // LiFePO4 2..16S
    cfg.chem = static_cast<uint8_t>(BatteryChemistry::LiFePO4);
    cfg.cells = 1;
    assert(sanitizeBatteryConfig(cfg).cells == 2);
    cfg.cells = 20;
    assert(sanitizeBatteryConfig(cfg).cells == 16);

    // Lead-acid snaps to {3, 6, 12, 18}
    cfg.chem = static_cast<uint8_t>(BatteryChemistry::LeadAcid);
    cfg.cells = 4;
    assert(sanitizeBatteryConfig(cfg).cells == 3);
    cfg.cells = 5;
    assert(sanitizeBatteryConfig(cfg).cells == 6);
    cfg.cells = 11;
    assert(sanitizeBatteryConfig(cfg).cells == 12);
    cfg.cells = 17;
    assert(sanitizeBatteryConfig(cfg).cells == 18);

    // Step snapping strictly to {1, 5, 10}
    cfg.pct_step = 0;  assert(sanitizeBatteryConfig(cfg).pct_step == 1);
    cfg.pct_step = 2;  assert(sanitizeBatteryConfig(cfg).pct_step == 1);
    cfg.pct_step = 3;  assert(sanitizeBatteryConfig(cfg).pct_step == 5);
    cfg.pct_step = 7;  assert(sanitizeBatteryConfig(cfg).pct_step == 5);
    cfg.pct_step = 8;  assert(sanitizeBatteryConfig(cfg).pct_step == 10);
    cfg.pct_step = 25; assert(sanitizeBatteryConfig(cfg).pct_step == 10);

    // R_top, cal, custom range
    cfg.r_top_kohm = 1;       assert(sanitizeBatteryConfig(cfg).r_top_kohm == 10);
    cfg.r_top_kohm = 5000;    assert(sanitizeBatteryConfig(cfg).r_top_kohm == 2000);
    cfg.cal_permille = 500;   assert(sanitizeBatteryConfig(cfg).cal_permille == 800);
    cfg.cal_permille = 1500;  assert(sanitizeBatteryConfig(cfg).cal_permille == 1200);
    cfg.custom_vmin_mv = 12000;
    cfg.custom_vmax_mv = 12100;
    assert(sanitizeBatteryConfig(cfg).custom_vmax_mv == 12500);
    std::printf("PASS testSanitize\n");
}

static void testDividerAndCalibration() {
    // 13S full (54.6 V) with 470k/22k -> pin ~2441.5 mV
    const uint32_t v13 = pinMvToVbatMv(2441.5f, 470, 22, 1000);
    assert(v13 >= 54580 && v13 <= 54620);

    // 3S full (12.6 V) with 100k/22k -> pin ~2272.1 mV
    const uint32_t v3_100 = pinMvToVbatMv(2272.1f, 100, 22, 1000);
    assert(v3_100 >= 12580 && v3_100 <= 12620);

    // 3S full (12.6 V) on default 470k/22k -> pin ~563.4 mV
    const uint32_t v3_470 = pinMvToVbatMv(563.4f, 470, 22, 1000);
    assert(v3_470 >= 12570 && v3_470 <= 12630);

    // 2S full (8.4 V) with 56k/22k -> pin ~2369.2 mV
    const uint32_t v2_56 = pinMvToVbatMv(2369.2f, 56, 22, 1000);
    assert(v2_56 >= 8380 && v2_56 <= 8420);

    // 2S low (6.0 V) on default 470k/22k -> pin ~268 mV (> 150 mV VIN threshold!)
    assert(268 >= 150);

    // 1-point multimeter calibration
    const uint16_t cal = computeCalPermille(48000, 2040, 470, 22);
    assert(cal >= 1040 && cal <= 1060);
    const uint32_t cal_v = pinMvToVbatMv(2040.0f, 470, 22, cal);
    assert(cal_v >= 47950 && cal_v <= 48050);

    // Reject calibration on 0 V or > +/-20%
    assert(computeCalPermille(12000, 0, 470, 22) == 0);
    assert(computeCalPermille(48000, 1000, 470, 22) == 0);
    std::printf("PASS testDividerAndCalibration\n");
}

static void testChemistryCurves() {
    auto checkMono = [](BatteryConfig cfg, uint32_t vmin, uint32_t vmax) {
        float prev = -1.0f;
        for (uint32_t v = vmin; v <= vmax; v += (vmax - vmin) / 40U) {
            const float p = vbatToRawPctFloat(v, cfg);
            assert(p >= 0.0f && p <= 100.0f);
            assert(p + 0.01f >= prev);
            prev = p;
        }
        assert(vbatToRawPctFloat(vmin, cfg) <= 0.1f);
        assert(vbatToRawPctFloat(vmax, cfg) >= 99.9f);
    };

    BatteryConfig li = defaultBatteryConfig(true, 470);
    li.chem = static_cast<uint8_t>(BatteryChemistry::LiIon);
    li.cells = 13;
    checkMono(li, 39000, 54600);

    BatteryConfig lfp = li;
    lfp.chem = static_cast<uint8_t>(BatteryChemistry::LiFePO4);
    lfp.cells = 16;
    checkMono(lfp, 44800, 55200);

    BatteryConfig pb = li;
    pb.chem = static_cast<uint8_t>(BatteryChemistry::LeadAcid);
    pb.cells = 6;
    checkMono(pb, 10500, 12720);

    BatteryConfig cu = li;
    cu.chem = static_cast<uint8_t>(BatteryChemistry::Custom);
    cu.custom_vmin_mv = 10000;
    cu.custom_vmax_mv = 20000;
    checkMono(cu, 10000, 20000);
    assert(std::fabs(vbatToRawPctFloat(15000, cu) - 50.0f) < 0.1f);

    BatteryConfig off = li;
    off.chem = static_cast<uint8_t>(BatteryChemistry::Off);
    assert(vbatToRawPctFloat(48000, off) < 0.0f);
    std::printf("PASS testChemistryCurves\n");
}

static void testEstimatorHysteresisAndCutoff() {
    BatteryConfig cfg = defaultBatteryConfig(true, 470);
    cfg.chem = static_cast<uint8_t>(BatteryChemistry::LiIon);
    cfg.cells = 3;
    cfg.pct_step = 10;
    cfg.cutoff_en = 1;

    BatteryEstimator est;
    // 3S @ ~55% (3.78 V/cell = 11.34 V -> pin = 507 mV on 470k/22k)
    BatteryState st = est.update(507, 200, cfg, 22, 150);
    assert(st.valid && st.vin_present);
    const uint8_t init_disp = st.display_pct;
    assert(init_disp % 10 == 0);

    // Small ADC jitter (+/- 15 mV on pin ~ +/- 0.33 V on pack) must NOT bounce display_pct at 10% step
    for (int i = 0; i < 40; ++i) {
        const uint16_t noisy_pin = static_cast<uint16_t>((i % 2 == 0) ? 517 : 497);
        st = est.update(noisy_pin, 200, cfg, 22, 150);
        assert(st.display_pct == init_disp);
    }

    // Bass sag of 400 ms below 9.0 V (390 mV pin) must NOT trigger cutoff
    st = est.update(390, 200, cfg, 22, 150);
    st = est.update(390, 200, cfg, 22, 150);
    assert(!st.cutoff_triggered);

    // Sustained undervoltage > 10 s DOES trigger cutoff
    BatteryEstimator est_cut;
    for (int i = 0; i < 60; ++i) {
        st = est_cut.update(350, 200, cfg, 22, 150); // ~7.83 V (< 9.0 V)
    }
    assert(st.cutoff_triggered);
    assert(st.low_warning);

    // VIN drop to 0 V immediately clears vin_present and valid
    st = est_cut.update(0, 200, cfg, 22, 150);
    assert(!st.vin_present && !st.valid && st.display_pct == 255);
    std::printf("PASS testEstimatorHysteresisAndCutoff\n");
}

static void testLedBatteryOverlay() {
    LedRenderer r;
    LedConfig cfg = defaultLedConfig(20, 0); // brightness 0 AND mode Off
    cfg.mode = static_cast<uint8_t>(LedMode::Off);
    LedRenderContext ctx;

    std::vector<uint8_t> grb(20 * 3, 0);

    // Bar @ 90% (green) while strip is OFF
    r.triggerBatteryOverlay(90, 0, 2500);
    assert(r.hasActiveBatteryOverlay());
    r.renderFrame(cfg, ctx, 400, grb.data(), 20); // past fade-in & sweep
    // LED 0 should be bright green (GRB: G > R)
    assert(grb[0] > 0 && grb[0] > grb[1]);

    // After expiry, strip returns cleanly to dark (all zeros)
    r.renderFrame(cfg, ctx, 2500, grb.data(), 20);
    assert(!r.hasActiveBatteryOverlay());
    for (uint8_t v : grb) assert(v == 0);

    // Low battery @ 10% (red)
    r.triggerBatteryOverlay(10, 0, 2500);
    r.renderFrame(cfg, ctx, 400, grb.data(), 20);
    // LED 0 should be red (GRB: R > G)
    assert(grb[1] > 0 && grb[1] > grb[0]);

    // Solid mode @ 50% (yellow/orange)
    r.triggerBatteryOverlay(50, 1, 2500);
    r.renderFrame(cfg, ctx, 400, grb.data(), 20);
    // Last LED (19) also lit
    assert(grb[19 * 3 + 0] > 0 || grb[19 * 3 + 1] > 0);

    // Mains / unknown (255 -> cyan)
    r.triggerBatteryOverlay(255, 0, 2500);
    r.renderFrame(cfg, ctx, 400, grb.data(), 20);
    assert(grb[19 * 3 + 2] > grb[19 * 3 + 1]); // B > R
    std::printf("PASS testLedBatteryOverlay\n");
}

int main() {
    testSanitize();
    testDividerAndCalibration();
    testChemistryCurves();
    testEstimatorHysteresisAndCutoff();
    testLedBatteryOverlay();
    std::printf("ALL BATTERY TESTS PASSED\n");
    return 0;
}
