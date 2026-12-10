import { DEFAULT_PEQ15_BANDS, PeqBand, PeqFilterType } from "../types/volti";

export interface RewParseResult {
    bands: PeqBand[];
    importedCount: number;
    skippedCount: number;
}

function mapFilterType(raw: string): PeqFilterType | null {
    const up = raw.toUpperCase();
    if (up === "PK" || up === "PEQ") return "pk";
    if (up === "LS" || up === "LSQ" || up === "LSC") return "ls";
    if (up === "HS" || up === "HSQ" || up === "HSC") return "hs";
    return null;
}

function parseNum(s: string): number {
    return parseFloat(s.replace(",", "."));
}

/**
 * Parse un export texte REW ("Filter 1: ON PK Fc 63.0 Hz Gain -5.2 dB Q 4.50").
 * Supporte jusqu'à 15 filtres PK / LS / HS et complète les slots restants à 0 dB (off).
 */
export function parseRewFilters(text: string): RewParseResult {
    const out: PeqBand[] = DEFAULT_PEQ15_BANDS.map((b) => ({
        ...b,
        gain: 0,
        enabled: false,
    }));

    let importedCount = 0;
    let skippedCount = 0;

    const lines = text.split(/\r?\n/);
    const re = /^\s*Filter\s+\d+\s*:\s*(ON|OFF)\s+([A-Za-z0-9]+)\s+Fc\s+([-+]?\d+(?:[.,]\d+)?)\s*Hz(?:\s+Gain\s+([-+]?\d+(?:[.,]\d+)?)\s*dB)?(?:\s+Q\s+([-+]?\d+(?:[.,]\d+)?))?/i;

    for (const line of lines) {
        const m = line.match(re);
        if (!m) continue;

        const on = m[1].toUpperCase() === "ON";
        const type = mapFilterType(m[2]);
        const fc = parseNum(m[3]);
        const gain = m[4] !== undefined ? parseNum(m[4]) : 0;
        const q = m[5] !== undefined ? parseNum(m[5]) : 0.71;

        if (!type || !Number.isFinite(fc) || !Number.isFinite(gain) || !Number.isFinite(q)) {
            skippedCount++;
            continue;
        }
        if (importedCount >= 15) {
            skippedCount++;
            continue;
        }

        out[importedCount] = {
            id: importedCount + 1,
            freq: Math.max(20, Math.min(20000, Math.round(fc * 10) / 10)),
            gain: Math.max(-18, Math.min(18, Math.round(gain * 100) / 100)),
            q: Math.max(0.2, Math.min(15, Math.round(q * 100) / 100)),
            type,
            enabled: on,
        };
        importedCount++;
    }

    return { bands: out, importedCount, skippedCount };
}
