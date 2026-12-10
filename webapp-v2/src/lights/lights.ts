/**
 * Bandeau LED (CHAR_LED) et DMX512 (CHAR_DMX) : types, catalogues et décodage.
 * Contrat : CONTEXT.md §0.1 (firmware main/led/*, commandes `led …` et `dmx …`).
 */

export const LIGHT_UUIDS = {
    LED: "a2d00008-5a3c-4f2e-9b10-1234567890ab",
    DMX: "a2d00009-5a3c-4f2e-9b10-1234567890ab",
} as const;

// ---------------------------------------------------------------------------
// Bandeau LED
// ---------------------------------------------------------------------------

export type LedModeId = "off" | "status" | "solid" | "breath" | "pulse" | "vu" | "spectrum" | "rainbow";

/** Ordre = valeur `m` du firmware (0..7). */
export const LED_MODE_IDS: LedModeId[] = ["off", "status", "solid", "breath", "pulse", "vu", "spectrum", "rainbow"];

export interface LedModeInfo {
    id: LedModeId;
    label: string;
    desc: string;
    /** Réglages utiles pour ce mode. */
    color?: boolean;
    speed?: boolean;
    sens?: boolean;
}

/** Modes proposés (hors « off », géré par l'interrupteur). */
export const LED_MODES: LedModeInfo[] = [
    { id: "status", label: "Témoin", desc: "Couleur de la source, clignote si coupé", speed: true },
    { id: "solid", label: "Couleur fixe", desc: "Une couleur, sans animation", color: true },
    { id: "breath", label: "Respiration", desc: "Variation lente et douce", color: true, speed: true },
    { id: "pulse", label: "Pulsation", desc: "Bat au rythme des graves", color: true, sens: true },
    { id: "vu", label: "VU-mètre", desc: "Niveau gauche / droite en barre", color: true, sens: true },
    { id: "spectrum", label: "Spectre", desc: "Graves, médiums et aigus en couleurs", color: true, sens: true },
    { id: "rainbow", label: "Arc-en-ciel", desc: "Défilement de couleurs, suit le volume", speed: true, sens: true },
];

export interface LedState {
    mode: LedModeId;
    bri: number;
    color: string;
    speed: number;
    sens: number;
    count: number;
    status: boolean;
    max: number;
}

export const DEFAULT_LED: LedState = {
    mode: "status",
    bri: 30,
    color: "#E2B857",
    speed: 50,
    sens: 60,
    count: 24,
    status: true,
    max: 120,
};

export interface LedWire {
    m: number;
    br: number;
    c: string;
    spd: number;
    sens: number;
    n: number;
    st: number;
    max: number;
}

export function decodeLed(w: Partial<LedWire>, prev: LedState = DEFAULT_LED): LedState {
    return {
        mode: typeof w.m === "number" ? LED_MODE_IDS[w.m] ?? prev.mode : prev.mode,
        bri: w.br ?? prev.bri,
        color: typeof w.c === "string" && /^#[0-9a-f]{6}$/i.test(w.c) ? w.c.toUpperCase() : prev.color,
        speed: w.spd ?? prev.speed,
        sens: w.sens ?? prev.sens,
        count: w.n ?? prev.count,
        status: w.st !== undefined ? w.st === 1 : prev.status,
        max: w.max ?? prev.max,
    };
}

/** Teintes proposées (charte Volti + couleurs d'ambiance). */
export const LIGHT_SWATCHES = ["#E2B857", "#FF7A1A", "#EF4444", "#EC4899", "#A855F7", "#38BDF8", "#10B981", "#F3F5F8"];

// ---------------------------------------------------------------------------
// DMX512
// ---------------------------------------------------------------------------

export interface DmxProfileInfo {
    id: string;
    label: string;
    channels: number;
    detail: string;
    moving?: boolean;
}

/** Ordre = valeur `prof` du firmware (0..10). */
export const DMX_PROFILES: DmxProfileInfo[] = [
    { id: "dim", label: "Gradateur", channels: 1, detail: "Intensité" },
    { id: "rgb", label: "RGB", channels: 3, detail: "R · G · B" },
    { id: "rgbw", label: "RGBW", channels: 4, detail: "R · G · B · Blanc" },
    { id: "rgbwa", label: "RGBWA", channels: 5, detail: "R · G · B · Blanc · Ambre" },
    { id: "drgb", label: "Dim + RGB", channels: 4, detail: "Intensité · R · G · B" },
    { id: "drgbw", label: "Dim + RGBW", channels: 5, detail: "Intensité · R · G · B · Blanc" },
    { id: "drgbwa", label: "Dim + RGBWA", channels: 6, detail: "Intensité · R · G · B · Blanc · Ambre" },
    { id: "drgbws", label: "Dim + RGBW + Strobe", channels: 6, detail: "Intensité · RGBW · Stroboscope" },
    { id: "drgbwas", label: "Dim + RGBWA + Strobe", channels: 7, detail: "Intensité · RGBWA · Stroboscope" },
    { id: "mh9", label: "Lyre 9 canaux", channels: 9, detail: "Pan · Tilt · Vitesse · Intensité · Strobe · RGBW", moving: true },
    { id: "mh11", label: "Lyre 11 canaux", channels: 11, detail: "Pan 16 bits · Tilt 16 bits · Vitesse · Intensité · Strobe · RGBW", moving: true },
];

/** Ordre = valeur `role` du firmware (0..6). */
export const DMX_ROLES = [
    { id: "all", label: "Toute la musique", desc: "Réagit au niveau global" },
    { id: "bass", label: "Graves", desc: "Suit la grosse caisse et la basse" },
    { id: "mid", label: "Médiums", desc: "Suit les voix et instruments" },
    { id: "high", label: "Aigus", desc: "Suit les cymbales et la brillance" },
    { id: "left", label: "Canal gauche", desc: "Niveau du canal gauche" },
    { id: "right", label: "Canal droit", desc: "Niveau du canal droit, lyre en miroir" },
    { id: "segment", label: "Segment du bandeau", desc: "Reprend une portion du bandeau LED" },
] as const;

/** Ordre = valeur `mm` du firmware (0..4). */
export const DMX_MH_MODES = [
    { id: "static", label: "Fixe" },
    { id: "sweep", label: "Balayage" },
    { id: "circle", label: "Cercle" },
    { id: "fig8", label: "En 8" },
    { id: "beat", label: "Au temps" },
] as const;

export const DMX_MAX_FIXTURES = 12;

export interface DmxFixture {
    /** 1..512, 0 = emplacement libre. */
    addr: number;
    prof: number;
    role: number;
    bri: number;
    en: boolean;
}

export interface DmxState {
    enabled: boolean;
    sync: boolean;
    blackout: boolean;
    bri: number;
    strobe: number;
    astrobe: boolean;
    flash: boolean;
    mhMode: number;
    mhSpeed: number;
    mhRange: number;
    pan: number;
    tilt: number;
    color: string;
    /** Dernier canal utilisé par les projecteurs. */
    lastChannel: number;
    fixtures: DmxFixture[];
}

export const EMPTY_FIXTURE: DmxFixture = { addr: 0, prof: 4, role: 0, bri: 100, en: true };

export const DEFAULT_DMX: DmxState = {
    enabled: false,
    sync: true,
    blackout: false,
    bri: 80,
    strobe: 0,
    astrobe: false,
    flash: false,
    mhMode: 1,
    mhSpeed: 45,
    mhRange: 50,
    pan: 128,
    tilt: 128,
    color: "#E2B857",
    lastChannel: 0,
    fixtures: Array.from({ length: DMX_MAX_FIXTURES }, () => ({ ...EMPTY_FIXTURE })),
};

export interface DmxWire {
    en: number;
    sy: number;
    bo: number;
    br: number;
    stb: number;
    ast: number;
    fl: number;
    mm: number;
    ms: number;
    mr: number;
    mp: number;
    mt: number;
    c: string;
    ch: number;
    f: number[][];
}

export function decodeDmx(w: Partial<DmxWire>, prev: DmxState = DEFAULT_DMX): DmxState {
    const fixtures = Array.isArray(w.f)
        ? Array.from({ length: DMX_MAX_FIXTURES }, (_, i) => {
              const r = w.f?.[i];
              if (!r || r.length < 5) return { ...EMPTY_FIXTURE };
              return { addr: r[0], prof: r[1], role: r[2], bri: r[3], en: r[4] !== 0 };
          })
        : prev.fixtures;
    return {
        enabled: w.en !== undefined ? w.en === 1 : prev.enabled,
        sync: w.sy !== undefined ? w.sy === 1 : prev.sync,
        blackout: w.bo !== undefined ? w.bo === 1 : prev.blackout,
        bri: w.br ?? prev.bri,
        strobe: w.stb ?? prev.strobe,
        astrobe: w.ast !== undefined ? w.ast === 1 : prev.astrobe,
        flash: w.fl !== undefined ? w.fl === 1 : prev.flash,
        mhMode: w.mm ?? prev.mhMode,
        mhSpeed: w.ms ?? prev.mhSpeed,
        mhRange: w.mr ?? prev.mhRange,
        pan: w.mp ?? prev.pan,
        tilt: w.mt ?? prev.tilt,
        color: typeof w.c === "string" && /^#[0-9a-f]{6}$/i.test(w.c) ? w.c.toUpperCase() : prev.color,
        lastChannel: w.ch ?? prev.lastChannel,
        fixtures,
    };
}

export const fixtureChannels = (f: DmxFixture) => DMX_PROFILES[f.prof]?.channels ?? 1;

/** Projecteurs dont les canaux se chevauchent avec ceux de `idx`. */
export function fixtureOverlaps(fixtures: DmxFixture[], idx: number): number[] {
    const a = fixtures[idx];
    if (!a || a.addr === 0) return [];
    const aEnd = a.addr + fixtureChannels(a) - 1;
    const out: number[] = [];
    fixtures.forEach((b, j) => {
        if (j === idx || b.addr === 0) return;
        const bEnd = b.addr + fixtureChannels(b) - 1;
        if (a.addr <= bEnd && b.addr <= aEnd) out.push(j);
    });
    return out;
}

/** Première adresse libre après les projecteurs existants. */
export function nextFreeAddress(fixtures: DmxFixture[]): number {
    const end = fixtures.reduce((m, f) => (f.addr ? Math.max(m, f.addr + fixtureChannels(f) - 1) : m), 0);
    return Math.min(512, end + 1);
}

export const formatFixCmd = (slot: number, f: DmxFixture) =>
    f.addr === 0
        ? `dmx fix ${slot + 1} off`
        : `dmx fix ${slot + 1} ${f.addr} ${DMX_PROFILES[f.prof]?.id ?? "drgb"} ${DMX_ROLES[f.role]?.id ?? "all"} ${f.bri} ${f.en ? 1 : 0}`;
