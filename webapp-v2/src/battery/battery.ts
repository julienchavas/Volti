/**
 * Batterie (CHAR_BAT) : types, catalogue et décodage.
 * Contrat : CONTEXT.md §0.1 (firmware main/control/battery_types.h, commandes `bat …`).
 */

export const BATTERY_UUID = "a2d0000c-5a3c-4f2e-9b10-1234567890ab";

export type BatteryChemId = "off" | "liion" | "lifepo4" | "pb" | "custom";

export interface BatteryChemInfo {
    id: BatteryChemId;
    label: string;
    desc: string;
    /** Tension d'une cellule vide / pleine (mV). */
    cellMv?: [number, number];
    /** Nombre de cellules accepté par le firmware. */
    cells?: number[];
}

const range = (a: number, b: number) => Array.from({ length: b - a + 1 }, (_, i) => a + i);

/** Ordre = valeur `ch` du firmware (0..4). */
export const BATTERY_CHEMS: BatteryChemInfo[] = [
    { id: "off", label: "Aucune", desc: "Alimentation secteur, pas de jauge" },
    { id: "liion", label: "Li-ion / LiPo", desc: "4,2 V par cellule pleine", cellMv: [3000, 4200], cells: range(2, 13) },
    { id: "lifepo4", label: "LiFePO4", desc: "3,45 V par cellule pleine", cellMv: [2800, 3450], cells: range(2, 16) },
    { id: "pb", label: "Plomb", desc: "Batteries 6, 12, 24 ou 36 V", cellMv: [1750, 2120], cells: [3, 6, 12, 18] },
    { id: "custom", label: "Personnalisée", desc: "Tensions vide et pleine saisies à la main" },
];

export const chemInfo = (id: BatteryChemId) => BATTERY_CHEMS.find((c) => c.id === id) ?? BATTERY_CHEMS[0];

export interface BatteryState {
    /** Tension mesurée (mV). */
    mv: number;
    /** Tension sur la broche ADC (mV). */
    pinMv: number;
    /** Charge affichée (arrondie au pas choisi), null = inconnue. */
    pct: number | null;
    /** Charge brute, null = inconnue. */
    rawPct: number | null;
    /** false = enceinte alimentée par l'USB seul. */
    vin: boolean;
    low: boolean;
    chem: BatteryChemId;
    cells: number;
    step: number;
    /** Résistance haute du pont diviseur (kΩ). */
    rtop: number;
    /** Étalonnage en millièmes (1000 = aucun). */
    cal: number;
    led: boolean;
    ledStyle: "bar" | "solid";
    cutoff: boolean;
    vmin: number;
    vmax: number;
    /** La carte sait mesurer sa batterie. */
    hw: boolean;
}

export const DEFAULT_BATTERY: BatteryState = {
    mv: 0,
    pinMv: 0,
    pct: null,
    rawPct: null,
    vin: false,
    low: false,
    chem: "liion",
    cells: 13,
    step: 5,
    rtop: 470,
    cal: 1000,
    led: true,
    ledStyle: "bar",
    cutoff: false,
    vmin: 39000,
    vmax: 54600,
    hw: false,
};

export interface BatteryWire {
    mv: number;
    pmv: number;
    pct: number;
    rpct: number;
    vin: number;
    low: number;
    ch: number;
    s: number;
    st: number;
    rt: number;
    cal: number;
    li: number;
    ls: number;
    co: number;
    vmin: number;
    vmax: number;
    hw: number;
}

const pctOrNull = (x: number | undefined) => (x === undefined || x < 0 || x > 100 ? null : x);

export function decodeBattery(w: Partial<BatteryWire>): BatteryState {
    const d = DEFAULT_BATTERY;
    return {
        mv: w.mv ?? d.mv,
        pinMv: w.pmv ?? d.pinMv,
        pct: pctOrNull(w.pct),
        rawPct: pctOrNull(w.rpct),
        vin: w.vin === 1,
        low: w.low === 1,
        chem: BATTERY_CHEMS[w.ch ?? 0]?.id ?? "off",
        cells: w.s ?? d.cells,
        step: w.st ?? d.step,
        rtop: w.rt ?? d.rtop,
        cal: w.cal ?? d.cal,
        led: w.li === 1,
        ledStyle: w.ls === 1 ? "solid" : "bar",
        cutoff: w.co === 1,
        vmin: w.vmin ?? 0,
        vmax: w.vmax ?? 0,
        hw: w.hw === 1,
    };
}

/** Nombre de cellules accepté le plus proche (même règle que le firmware). */
export function snapCells(chem: BatteryChemId, cells: number): number {
    const allowed = chemInfo(chem).cells;
    if (!allowed) return Math.min(16, cells);
    return allowed.reduce((best, c) => (Math.abs(c - cells) < Math.abs(best - cells) ? c : best));
}

/** Change le type ou le nombre de cellules, plage de tension recalculée pour un affichage immédiat. */
export function withPack(b: BatteryState, chem: BatteryChemId, cells: number): BatteryState {
    const n = snapCells(chem, cells);
    const cell = chemInfo(chem).cellMv;
    if (cell) return { ...b, chem, cells: n, vmin: cell[0] * n, vmax: cell[1] * n };
    if (chem === "off") return { ...b, chem, cells: n, vmin: 0, vmax: 0 };
    // « Personnalisée » : bornes d'usine du firmware en attendant la relecture des vraies
    return { ...b, chem, cells: n, vmin: 9000, vmax: 12600 };
}

/** « 48,9 V » */
export const fmtVolts = (mv: number, digits = 1) => `${(mv / 1000).toFixed(digits).replace(".", ",")} V`;

/** Saisie « 48,9 » ou « 48.9 » ; null si ce n'est pas un nombre. */
export function parseDecimal(text: string): number | null {
    const t = text.trim().replace(",", ".");
    return /^\d+(\.\d+)?$/.test(t) ? Number(t) : null;
}

/** Vérifie une tension lue au multimètre : le firmware refuse une correction de plus de ±20 %. */
export function calInRange(b: BatteryState, volts: number): boolean {
    const uncal = (b.mv * 1000) / b.cal;
    if (uncal < 2000) return false;
    const cal = (volts * 1e6) / uncal;
    return cal >= 800 && cal <= 1200;
}

/** Bornes acceptées par `bat range`. */
export const validRange = (vmin: number, vmax: number) => vmin >= 5 && vmax <= 60 && vmax >= vmin + 0.5;

/** Tension hors de la plage choisie : type ou nombre de cellules probablement faux, ou batterie vide. */
export function packMismatch(b: BatteryState): "below" | "above" | null {
    if (!b.vin || b.chem === "off" || b.vmax <= 0) return null;
    return b.mv < b.vmin ? "below" : b.mv > b.vmax * 1.03 ? "above" : null;
}
