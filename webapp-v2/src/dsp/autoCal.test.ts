// Auto-contrôle de la calibration (hors navigateur) :
// npx esbuild src/dsp/autoCal.test.ts --bundle --platform=node --log-level=warning | node
import { bandGainDb } from "./biquadCurve";
import { CAL_FREQS, compensateMic, demoResponse, fitCalibration, roomResponse, smoothSpectrum, validRatio } from "./autoCal";

let failed = 0;
const check = (ok: boolean, msg: string) => {
    console.log(`${ok ? "PASS" : "FAIL"} ${msg}`);
    if (!ok) failed++;
};
const corrAt = (fit: ReturnType<typeof fitCalibration>, f: number) => fit.bands.reduce((s, b) => s + bandGainDb(b, f), 0);

// 1. Spectre plat → 0 dB partout
const flat = smoothSpectrum(new Float64Array(16384).fill(1), 48000 / 32768);
check(flat.every((d) => Math.abs(d) < 1e-9), "spectre plat lissé = 0 dB");

// 2. Réponse = micro − émis, validité par rapport au silence
const mic = CAL_FREQS.map(() => -40);
const ref = CAL_FREQS.map(() => -43);
const ok = roomResponse(mic, ref, CAL_FREQS.map(() => -60));
check(ok.db.every((d) => d === 3) && validRatio(ok) === 1, "réponse +3 dB, mesure valide");
check(validRatio(roomResponse(mic, ref, CAL_FREQS.map(() => -45))) === 0, "silence trop proche → mesure rejetée");

// 3. Réponse plate → aucun filtre
check(fitCalibration({ db: CAL_FREQS.map(() => 0), valid: CAL_FREQS.map(() => true) }).count === 0, "réponse plate → 0 filtre");

// 4. Deux modes (+9 dB à 63 Hz, +5 dB à 320 Hz) et un creux à 180 Hz
const demo = demoResponse();
const fit = fitCalibration(demo);
const resid = CAL_FREQS.map((f, i) => (f >= 50 && f <= 1000 ? demo.db[i] + corrAt(fit, f) : -99));
check(fit.bands.every((b) => b.gain <= 0), `uniquement des coupes (${fit.count} filtres)`);
check(Math.abs(fit.bands[0].freq - 63) <= 6, `1er filtre sur le mode à 63 Hz (${fit.bands[0].freq} Hz, ${fit.bands[0].gain} dB, Q ${fit.bands[0].q})`);
check(Math.max(...resid) <= 2, `excès résiduel 50 Hz–1 kHz ≤ 2 dB (${Math.max(...resid).toFixed(2)} dB)`);
check(corrAt(fit, 180) <= 0.01, `creux à 180 Hz non rempli (${corrAt(fit, 180).toFixed(2)} dB)`);

// 5. Excès énorme : la coupe reste bornée
const huge = fitCalibration({ db: CAL_FREQS.map((f) => (Math.abs(Math.log2(f / 100)) < 0.3 ? 25 : 0)), valid: CAL_FREQS.map(() => true) });
const deepest = Math.min(...CAL_FREQS.map((f) => corrAt(huge, f)));
check(huge.count <= 15 && deepest >= -14, `coupe bornée (${deepest.toFixed(1)} dB, ${huge.count} filtres)`);

// 6. Compensation du micro : une mesure qui ne contient que la chute du micro redevient plate
const micPts: [number, number][] = [[10000, 0], [50, -10], [100, -3], [1000, 0], [1000, 0]];
const micAt = (f: number) => (f <= 50 ? -10 : f <= 100 ? -10 + 7 * Math.log2(f / 50) : f <= 1000 ? -3 + 3 * (Math.log(f / 100) / Math.log(10)) : 0);
const comp = compensateMic({ db: CAL_FREQS.map(micAt), valid: CAL_FREQS.map(() => true) }, micPts);
check(Math.max(...comp.db.map(Math.abs)) < 1e-9, "chute du micro retirée (hors plage : extrémités prolongées)");
check(compensateMic(demo, []) === demo, "sans courbe fabricant : mesure inchangée");

if (failed) {
    console.log(`${failed} échec(s)`);
    throw new Error("autoCal");
}
console.log("ALL PASS");
