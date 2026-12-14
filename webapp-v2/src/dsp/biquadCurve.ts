import { DspParams, EqMode, PeqBand } from "../types/volti";

interface BiquadCoeffs {
    b0: number;
    b1: number;
    b2: number;
    a1: number;
    a2: number;
}

export interface CurvePoint {
    f: number;
    db: number;
}

export interface ComputedCurves {
    noComfortPts: CurvePoint[];
    withComfortPts: CurvePoint[];
    withDynBassPts: CurvePoint[];
}

function calcHighPass(f0: number, q: number, fs: number): BiquadCoeffs {
    const w0 = (2 * Math.PI * f0) / fs;
    const cosW0 = Math.cos(w0);
    const alpha = Math.sin(w0) / (2 * q);
    const a0 = 1 + alpha;
    return {
        b0: (1 + cosW0) / 2 / a0,
        b1: -(1 + cosW0) / a0,
        b2: (1 + cosW0) / 2 / a0,
        a1: (-2 * cosW0) / a0,
        a2: (1 - alpha) / a0,
    };
}

function calcPeaking(f0: number, q: number, dbGain: number, fs: number): BiquadCoeffs {
    const A = Math.pow(10, dbGain / 40);
    const w0 = (2 * Math.PI * f0) / fs;
    const cosW0 = Math.cos(w0);
    const alpha = Math.sin(w0) / (2 * q);
    const a0 = 1 + alpha / A;
    return {
        b0: (1 + alpha * A) / a0,
        b1: (-2 * cosW0) / a0,
        b2: (1 - alpha * A) / a0,
        a1: (-2 * cosW0) / a0,
        a2: (1 - alpha / A) / a0,
    };
}

function calcLowShelf(f0: number, dbGain: number, fs: number): BiquadCoeffs {
    const A = Math.pow(10, dbGain / 40);
    const w0 = (2 * Math.PI * f0) / fs;
    const cosW0 = Math.cos(w0);
    const sinW0 = Math.sin(w0);
    const alpha = (sinW0 / 2) * Math.SQRT2;
    const twoSqrtAAlpha = 2 * Math.sqrt(A) * alpha;
    const a0 = A + 1 + (A - 1) * cosW0 + twoSqrtAAlpha;
    return {
        b0: (A * (A + 1 - (A - 1) * cosW0 + twoSqrtAAlpha)) / a0,
        b1: (2 * A * (A - 1 - (A + 1) * cosW0)) / a0,
        b2: (A * (A + 1 - (A - 1) * cosW0 - twoSqrtAAlpha)) / a0,
        a1: (-2 * (A - 1 + (A + 1) * cosW0)) / a0,
        a2: (A + 1 + (A - 1) * cosW0 - twoSqrtAAlpha) / a0,
    };
}

function calcHighShelf(f0: number, dbGain: number, fs: number): BiquadCoeffs {
    const A = Math.pow(10, dbGain / 40);
    const w0 = (2 * Math.PI * f0) / fs;
    const cosW0 = Math.cos(w0);
    const sinW0 = Math.sin(w0);
    const alpha = (sinW0 / 2) * Math.SQRT2;
    const twoSqrtAAlpha = 2 * Math.sqrt(A) * alpha;
    const a0 = A + 1 - (A - 1) * cosW0 + twoSqrtAAlpha;
    return {
        b0: (A * (A + 1 + (A - 1) * cosW0 + twoSqrtAAlpha)) / a0,
        b1: (-2 * A * (A - 1 + (A + 1) * cosW0)) / a0,
        b2: (A * (A + 1 + (A - 1) * cosW0 - twoSqrtAAlpha)) / a0,
        a1: (2 * (A - 1 - (A + 1) * cosW0)) / a0,
        a2: (A + 1 - (A - 1) * cosW0 - twoSqrtAAlpha) / a0,
    };
}

function magDbAtFreq(c: BiquadCoeffs, f: number, fs: number): number {
    const w = (2 * Math.PI * f) / fs;
    const cos1 = Math.cos(w);
    const sin1 = Math.sin(w);
    const cos2 = Math.cos(2 * w);
    const sin2 = Math.sin(2 * w);

    const numRe = c.b0 + c.b1 * cos1 + c.b2 * cos2;
    const numIm = -(c.b1 * sin1 + c.b2 * sin2);
    const denRe = 1 + c.a1 * cos1 + c.a2 * cos2;
    const denIm = -(c.a1 * sin1 + c.a2 * sin2);

    const magSq = (numRe * numRe + numIm * numIm) / Math.max(1e-20, denRe * denRe + denIm * denIm);
    return 10 * Math.log10(Math.max(1e-12, magSq));
}

const clampDb = (db: number) => Math.max(-18, Math.min(18, db));

function peqToBiquad(b: PeqBand, fs: number): BiquadCoeffs | null {
    if (!b.enabled || Math.abs(b.gain) <= 0.01) return null;
    const fc = Math.max(20, Math.min(20000, b.freq));
    const q = Math.max(0.2, Math.min(15, b.q));
    if (b.type === "ls") return calcLowShelfQ(fc, q, b.gain, fs);
    if (b.type === "hs") return calcHighShelfQ(fc, q, b.gain, fs);
    return calcPeaking(fc, q, b.gain, fs);
}

/** Gain (dB) d'une bande PEQ à la fréquence f (0 si la bande est inactive). */
export function bandGainDb(b: PeqBand, f: number): number {
    const flt = peqToBiquad(b, 48000);
    return flt ? magDbAtFreq(flt, f, 48000) : 0;
}

function calcLowShelfQ(f0: number, q: number, dbGain: number, fs: number): BiquadCoeffs {
    const A = Math.pow(10, dbGain / 40);
    const w0 = (2 * Math.PI * f0) / fs;
    const cosW0 = Math.cos(w0);
    const alpha = Math.sin(w0) / (2 * q);
    const twoSqrtAAlpha = 2 * Math.sqrt(A) * alpha;
    const a0 = A + 1 + (A - 1) * cosW0 + twoSqrtAAlpha;
    return {
        b0: (A * (A + 1 - (A - 1) * cosW0 + twoSqrtAAlpha)) / a0,
        b1: (2 * A * (A - 1 - (A + 1) * cosW0)) / a0,
        b2: (A * (A + 1 - (A - 1) * cosW0 - twoSqrtAAlpha)) / a0,
        a1: (-2 * (A - 1 + (A + 1) * cosW0)) / a0,
        a2: (A + 1 + (A - 1) * cosW0 - twoSqrtAAlpha) / a0,
    };
}

function calcHighShelfQ(f0: number, q: number, dbGain: number, fs: number): BiquadCoeffs {
    const A = Math.pow(10, dbGain / 40);
    const w0 = (2 * Math.PI * f0) / fs;
    const cosW0 = Math.cos(w0);
    const alpha = Math.sin(w0) / (2 * q);
    const twoSqrtAAlpha = 2 * Math.sqrt(A) * alpha;
    const a0 = A + 1 - (A - 1) * cosW0 + twoSqrtAAlpha;
    return {
        b0: (A * (A + 1 + (A - 1) * cosW0 + twoSqrtAAlpha)) / a0,
        b1: (-2 * A * (A - 1 + (A + 1) * cosW0)) / a0,
        b2: (A * (A + 1 + (A - 1) * cosW0 - twoSqrtAAlpha)) / a0,
        a1: (2 * (A - 1 - (A + 1) * cosW0)) / a0,
        a2: (A + 1 - (A - 1) * cosW0 - twoSqrtAAlpha) / a0,
    };
}

export function computeBandsOnlyCurve(bands: PeqBand[], count = 160): CurvePoint[] {
    const fs = 48000;
    const filters: BiquadCoeffs[] = [];
    for (const b of bands) {
        const flt = peqToBiquad(b, fs);
        if (flt) filters.push(flt);
    }
    const minLog = Math.log10(20);
    const maxLog = Math.log10(20000);
    const pts: CurvePoint[] = [];
    for (let i = 0; i < count; i++) {
        const f = Math.pow(10, minLog + ((maxLog - minLog) * i) / (count - 1));
        let db = 0;
        for (const flt of filters) db += magDbAtFreq(flt, f, fs);
        pts.push({ f, db: clampDb(db) });
    }
    return pts;
}

export function computeResponseCurves(
    p: DspParams,
    count = 160,
    eqMode: EqMode = "simple",
    peqBands?: PeqBand[]
): ComputedCurves {
    const fs = 48000;
    const baseFilters: BiquadCoeffs[] = [
        calcHighPass(p.sub_freq, Math.SQRT1_2, fs),
    ];

    if (eqMode === "peq15" && peqBands) {
        for (const b of peqBands) {
            const flt = peqToBiquad(b, fs);
            if (flt) baseFilters.push(flt);
        }
    } else {
        baseFilters.push(
            calcLowShelf(120, p.eq_bass, fs),
            calcPeaking(1000, 1.0, p.eq_mid, fs),
            calcHighShelf(6500, p.eq_treble, fs)
        );
    }

    // Filtre anti-agression auditive (notch/peaking centré sur comfort_freq)
    const comfortFilter = calcPeaking(p.comfort_freq, 1.8, -Math.max(0, p.comfort_db), fs);

    // Enveloppe indicative du Dynamic Bass Boost (shelf bas autour de bass_freq)
    const dynBassFilter = calcLowShelf(p.bass_freq, Math.max(0, p.bass_gain), fs);

    const minLog = Math.log10(20);
    const maxLog = Math.log10(20000);

    const noComfortPts: CurvePoint[] = [];
    const withComfortPts: CurvePoint[] = [];
    const withDynBassPts: CurvePoint[] = [];

    for (let i = 0; i < count; i++) {
        const f = Math.pow(10, minLog + ((maxLog - minLog) * i) / (count - 1));
        let baseDb = 0;
        for (const flt of baseFilters) baseDb += magDbAtFreq(flt, f, fs);

        const comfortDelta = magDbAtFreq(comfortFilter, f, fs);
        const activeBase = p.comfort >= 0.5 ? baseDb + comfortDelta : baseDb;
        const dynDb = activeBase + magDbAtFreq(dynBassFilter, f, fs);

        noComfortPts.push({ f, db: clampDb(baseDb) });
        withComfortPts.push({ f, db: clampDb(baseDb + comfortDelta) });
        withDynBassPts.push({ f, db: clampDb(dynDb) });
    }

    return { noComfortPts, withComfortPts, withDynBassPts };
}