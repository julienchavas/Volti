import { DEFAULT_PEQ15_BANDS, PeqBand } from "../types/volti";
import { bandGainDb, CurvePoint } from "./biquadCurve";

/**
 * Calibration de la pièce au micro du téléphone : bruit rose joué par le téléphone (Bluetooth → Volti),
 * spectre micro / spectre émis = réponse enceinte + pièce, puis jusqu'à 15 coupes PK dans la banque `cal`.
 * Seuls les excès 50 Hz – 1 kHz sont corrigés (modes de la pièce) : un micro de téléphone n'est pas
 * fiable aux extrémités et remplir un creux de pièce gaspille la réserve de l'ampli.
 */

/** Grille de mesure : 1/24 d'octave de 40 Hz à 16 kHz. */
export const CAL_FREQS: number[] = [];
for (let f = 40; f <= 16000; f *= 2 ** (1 / 24)) CAL_FREQS.push(f);

const FIT_LO = 50;
const FIT_HI = 1000;
const REF_LO = 300;
const REF_HI = 3000;
const MIN_SNR_DB = 10;
const THRESHOLD_DB = 1.5;
const MAX_CUT_DB = 12;

export interface RoomResponse {
    /** Réponse relative (dB) sur CAL_FREQS. */
    db: number[];
    /** Point exploitable (rapport signal/bruit suffisant). */
    valid: boolean[];
}

export interface CalFit {
    bands: PeqBand[];
    /** Réponse mesurée, recentrée sur le niveau médium (points valides). */
    measured: CurvePoint[];
    count: number;
    maxCut: number;
}

/** Puissance moyenne (dB) sur ±1/12 d'octave autour de chaque fréquence (lissage 1/6 d'octave). */
export function smoothSpectrum(power: Float64Array, binHz: number): number[] {
    return CAL_FREQS.map((fc) => {
        const lo = Math.max(1, Math.floor((fc * 2 ** (-1 / 12)) / binHz));
        const hi = Math.min(power.length - 1, Math.ceil((fc * 2 ** (1 / 12)) / binHz));
        let s = 0;
        for (let k = lo; k <= hi; k++) s += power[k];
        return 10 * Math.log10(s / (hi - lo + 1) + 1e-20);
    });
}

/** Réponse = micro − émis ; point valide si le bruit rose dépasse le silence d'au moins 10 dB. */
export function roomResponse(mic: number[], ref: number[], floor: number[]): RoomResponse {
    return { db: mic.map((m, i) => m - ref[i]), valid: mic.map((m, i) => m - floor[i] >= MIN_SNR_DB) };
}

/** Part des points valides dans la bande utile (100 Hz – 3 kHz) : sous 0,6 la mesure est rejetée. */
export function validRatio(r: RoomResponse): number {
    let n = 0;
    let ok = 0;
    CAL_FREQS.forEach((f, i) => {
        if (f < 100 || f > REF_HI) return;
        n++;
        if (r.valid[i]) ok++;
    });
    return n ? ok / n : 0;
}

/**
 * Retire la courbe connue du micro (données fabricant, dB par fréquence) de la mesure : interpolation en
 * échelle log, valeurs des extrémités prolongées hors plage, correction bornée à ±20 dB.
 */
export function compensateMic(r: RoomResponse, points: [number, number][]): RoomResponse {
    const pts = points.filter(([f, d]) => f > 0 && Number.isFinite(d)).sort((a, b) => a[0] - b[0]);
    if (pts.length < 2) return r;
    const at = (f: number) => {
        if (f <= pts[0][0]) return pts[0][1];
        const i = pts.findIndex(([pf]) => pf >= f);
        if (i < 0) return pts[pts.length - 1][1];
        const [f0, d0] = pts[i - 1];
        const [f1, d1] = pts[i];
        return f1 > f0 ? d0 + ((d1 - d0) * Math.log(f / f0)) / Math.log(f1 / f0) : d1;
    };
    return { db: r.db.map((d, i) => d - Math.max(-20, Math.min(20, at(CAL_FREQS[i])))), valid: r.valid };
}

const round = (x: number, d: number) => Math.round(x * 10 ** d) / 10 ** d;

/** Coupes PK gloutonnes : le plus gros excès d'abord, largeur prise à mi-hauteur, 15 filtres au plus. */
export function fitCalibration(r: RoomResponse): CalFit {
    const n = CAL_FREQS.length;
    const ref = mean(CAL_FREQS.map((f, i) => (r.valid[i] && f >= REF_LO && f <= REF_HI ? r.db[i] : NaN)));
    const err = r.db.map((d) => d - ref);
    const corr = new Array<number>(n).fill(0);
    const done = new Set<number>();
    const bands: PeqBand[] = DEFAULT_PEQ15_BANDS.map((b) => ({ ...b, gain: 0, enabled: false }));
    let count = 0;

    for (let guard = 0; count < 15 && guard < 200; guard++) {
        const res = err.map((e, i) => e + corr[i]);
        let best = -1;
        for (let i = 0; i < n; i++) {
            if (!r.valid[i] || done.has(i) || CAL_FREQS[i] < FIT_LO || CAL_FREQS[i] > FIT_HI) continue;
            if (best < 0 || res[i] > res[best]) best = i;
        }
        if (best < 0 || res[best] < THRESHOLD_DB) break;
        // Réserve restante : jamais plus de 12 dB de coupe cumulée à un même endroit
        const cut = Math.min(res[best], MAX_CUT_DB + corr[best]);
        if (cut < THRESHOLD_DB) {
            done.add(best);
            continue;
        }
        const half = res[best] / 2;
        let a = best;
        while (a > 0 && res[a - 1] > half) a--;
        let b = best;
        while (b < n - 1 && res[b + 1] > half) b++;
        const bw = 2 ** Math.max(1 / 6, Math.log2(CAL_FREQS[b] / CAL_FREQS[a]));
        const band: PeqBand = {
            id: count + 1,
            type: "pk",
            freq: Math.round(CAL_FREQS[best]),
            gain: -round(cut, 1),
            q: round(Math.max(0.7, Math.min(8, Math.sqrt(bw) / (bw - 1))), 2),
            enabled: true,
        };
        bands[count++] = band;
        for (let i = 0; i < n; i++) corr[i] += bandGainDb(band, CAL_FREQS[i]);
    }

    return {
        bands,
        measured: CAL_FREQS.flatMap((f, i) => (r.valid[i] ? [{ f, db: err[i] }] : [])),
        count,
        maxCut: Math.max(0, ...bands.map((b) => -b.gain)),
    };
}

function mean(xs: number[]): number {
    const ok = xs.filter(Number.isFinite);
    return ok.length ? ok.reduce((s, x) => s + x, 0) / ok.length : 0;
}

/** Bruit rose (filtre de Paul Kellet), crête à −6 dBFS. */
function pinkNoise(ctx: AudioContext, seconds: number): AudioBuffer {
    const len = Math.floor(ctx.sampleRate * seconds);
    const buf = ctx.createBuffer(1, len, ctx.sampleRate);
    const d = buf.getChannelData(0);
    let b0 = 0;
    let b1 = 0;
    let b2 = 0;
    let peak = 0;
    for (let i = 0; i < len; i++) {
        const w = Math.random() * 2 - 1;
        b0 = 0.99765 * b0 + w * 0.099046;
        b1 = 0.963 * b1 + w * 0.2965164;
        b2 = 0.57 * b2 + w * 1.0526913;
        d[i] = b0 + b1 + b2 + w * 0.1848;
        peak = Math.max(peak, Math.abs(d[i]));
    }
    for (let i = 0; i < len; i++) d[i] *= 0.5 / peak;
    return buf;
}

const wait = (ms: number) => new Promise((r) => setTimeout(r, ms));

/**
 * Mesure au micro (~10 s). À appeler directement depuis un clic : l'AudioContext est créé avant le
 * premier `await` pour garder l'autorisation de lecture. `isCancelled` est relu entre les étapes.
 */
export async function measureRoom(
    onProgress: (label: string, pct: number) => void,
    isCancelled: () => boolean
): Promise<RoomResponse> {
    const ctx = new AudioContext();
    let stream: MediaStream | null = null;
    try {
        // Sans traitement vocal : Android garde alors la sortie média sur le Bluetooth.
        stream = await navigator.mediaDevices.getUserMedia({
            audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false },
        });
        await ctx.resume();
        const analyser = () => {
            const a = ctx.createAnalyser();
            a.fftSize = 32768;
            a.smoothingTimeConstant = 0;
            return a;
        };
        const mic = analyser();
        const emitted = analyser();
        ctx.createMediaStreamSource(stream).connect(mic);
        const binHz = ctx.sampleRate / mic.fftSize;

        // Moyenne de puissance par bin sur `ms`, lue toutes les 200 ms.
        const average = async (nodes: AnalyserNode[], ms: number, from: number, to: number, label: string) => {
            const acc = nodes.map(() => new Float64Array(mic.frequencyBinCount));
            const tmp = new Float32Array(mic.frequencyBinCount);
            const steps = Math.round(ms / 200);
            for (let s = 0; s < steps; s++) {
                await wait(200);
                if (isCancelled()) throw new Error("cancelled");
                nodes.forEach((node, n) => {
                    node.getFloatFrequencyData(tmp);
                    for (let k = 0; k < tmp.length; k++) acc[n][k] += 10 ** (tmp[k] / 10);
                });
                onProgress(label, from + ((to - from) * (s + 1)) / steps);
            }
            return acc.map((p) => smoothSpectrum(p, binHz));
        };

        const [floor] = await average([mic], 2000, 0, 20, "Écoute du silence…");
        const noise = ctx.createBufferSource();
        noise.buffer = pinkNoise(ctx, 8);
        noise.loop = true;
        noise.connect(ctx.destination);
        noise.connect(emitted);
        noise.start();
        try {
            onProgress("Bruit rose en cours…", 20);
            await wait(1500); // latence Bluetooth
            const [m, e] = await average([mic, emitted], 6000, 20, 100, "Mesure en cours…");
            return roomResponse(m, e, floor);
        } finally {
            noise.stop();
        }
    } finally {
        stream?.getTracks().forEach((t) => t.stop());
        void ctx.close();
    }
}

/** Réponse simulée pour le mode démo : deux modes de pièce et un creux. */
export function demoResponse(): RoomResponse {
    const peak = (f: number, fc: number, g: number, q: number) => g / (1 + (q * (f / fc - fc / f)) ** 2);
    return {
        db: CAL_FREQS.map(
            (f) => peak(f, 63, 9, 4) + peak(f, 180, -8, 3) + peak(f, 320, 5, 2) - (f < 60 ? 12 * Math.log2(60 / f) : 0)
        ),
        valid: CAL_FREQS.map(() => true),
    };
}
