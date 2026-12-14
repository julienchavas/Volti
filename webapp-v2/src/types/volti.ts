export const BLE_UUIDS = {
    SERVICE: "a2d00001-5a3c-4f2e-9b10-1234567890ab",
    CMD: "a2d00002-5a3c-4f2e-9b10-1234567890ab",
    STATE: "a2d00003-5a3c-4f2e-9b10-1234567890ab",
    CAL: "a2d00004-5a3c-4f2e-9b10-1234567890ab",
    PEQ: "a2d00005-5a3c-4f2e-9b10-1234567890ab",
    MEDIA: "a2d00006-5a3c-4f2e-9b10-1234567890ab",
    REPLY: "a2d00007-5a3c-4f2e-9b10-1234567890ab",
    METER: "a2d0000b-5a3c-4f2e-9b10-1234567890ab",
} as const;

/** CHAR_METER : niveaux de sortie du DSP (0–255 linéaire, 255 = pleine échelle), ~10 Hz pendant l'abonnement. */
export interface MeterFrame {
    /** Crête gauche / droite. */
    l: number;
    r: number;
    /** Enveloppes graves / médiums / aigus. */
    b: number;
    m: number;
    h: number;
    /** Action du limiteur (0 = au repos). */
    lim: number;
}
export type MeterListener = (frame: MeterFrame) => void;

export const SRC_MODES = ["auto", "bt", "aux", "mix"] as const;
export type SourceMode = (typeof SRC_MODES)[number];

export const SRC_LABELS: Record<SourceMode, string> = {
    auto: "Auto",
    bt: "Bluetooth",
    aux: "AUX",
    mix: "Mix",
};

export const ACTIVE_SOURCE_LABELS = [
    "En veille",
    "Bluetooth",
    "AUX Analogique",
    "Mix (BT + AUX)",
] as const;

export const PRESET_LIST = [
    { id: "flat", label: "Flat", desc: "Réponse linéaire" },
    { id: "small_spk", label: "Small Speaker", desc: "Optimisé compact" },
    { id: "bookshelf", label: "Bookshelf", desc: "Équilibre salon" },
    { id: "deep_club", label: "Deep Club", desc: "Graves profonds" },
    { id: "relax", label: "Relax 3.5k", desc: "Écoute douce" },
    { id: "karaoke", label: "Karaoké", desc: "Voix + écho" },
] as const;

export const CODEC_IN_VALUES = ["lin1", "lin2", "diff1", "diff2"] as const;
export const CODEC_OUT_VALUES = ["both", "out1", "out2"] as const;

export interface CodecHardwareState {
    in: number;
    pga: number;
    out: number;
    vol: number;
    m: number;
    mb: number;
}

export interface DspParams {
    bypass: number;
    comfort: number;
    mic_hpf: number;
    master_vol: number;
    eq_bass: number;
    eq_mid: number;
    eq_treble: number;
    comfort_db: number;
    comfort_freq: number;
    bt_mix: number;
    aux_mix: number;
    echo_mix: number;
    echo_ms: number;
    sub_freq: number;
    bass_freq: number;
    bass_gain: number;
    out_gain: number;
    harm_drive: number;
    harm_mix: number;
    harm_lo: number;
    harm_hi: number;
    dyn_thresh: number;
    dyn_ratio: number;
    att_ms: number;
    rel_ms: number;
    // Effets d'écoute et sortie (firmware : tableau "x" du JSON d'état, voir FX_KEYS)
    loudness: number;
    night: number;
    voice: number;
    width: number;
    xover: number;
    xo_freq: number;
    xo_delay: number;
}

export type FlagParamKey = "bypass" | "comfort" | "mic_hpf" | "loudness" | "night" | "voice" | "xover";
export type NumericParamKey = Exclude<keyof DspParams, FlagParamKey>;

/** Ordre du tableau "x" envoyé par le firmware (hors de "p" pour tenir dans une notification BLE). */
export const FX_KEYS = ["loudness", "night", "voice", "width", "xover", "xo_freq", "xo_delay"] as const;

export function fxFromWire(x: number[] | undefined): Partial<DspParams> {
    if (!Array.isArray(x)) return {};
    return Object.fromEntries(FX_KEYS.map((k, i) => [k, x[i]]).filter(([, v]) => typeof v === "number"));
}

/** Réglages de câblage : jamais appliqués par un profil (un tweeter recevrait tout le spectre). */
export const WIRING_KEYS = new Set<string>(["xover", "xo_freq", "xo_delay"]);

export type EqMode = "simple" | "peq15";
export type PeqFilterType = "pk" | "ls" | "hs";

export interface PeqBand {
    id: number;
    freq: number;
    gain: number;
    q: number;
    type: PeqFilterType;
    enabled: boolean;
}

const PEQ15_FREQS = [25, 40, 63, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 16000];

export const DEFAULT_PEQ15_BANDS: PeqBand[] = PEQ15_FREQS.map((freq, idx) => ({
    id: idx + 1,
    freq,
    gain: 0,
    q: 1.4,
    type: "pk",
    enabled: true,
}));

// Contrôle média AVRCP (caractéristique MEDIA a2d00006, JSON compact du firmware)
export type MediaCommand = "play" | "pause" | "toggle" | "next" | "prev" | "stop";

/** Statut AVRCP (valeurs identiques à esp_avrc_playback_stat_t côté firmware). */
export enum MediaPlayStatus {
    Stopped = 0,
    Playing = 1,
    Paused = 2,
    FwdSeek = 3,
    RevSeek = 4,
    Unknown = 255,
}

/** Charge utile brute de la caractéristique MEDIA. */
export interface MediaWire {
    c: number; // AVRCP connecté (0/1)
    s: number; // MediaPlayStatus
    t: string; // titre
    a: string; // artiste
    al: string; // album
    d: number; // durée (ms, 0 = inconnue)
    p: number; // position (ms) au moment de l'envoi
    v?: number; // volume AVRCP du téléphone (0..100)
}

export interface MediaTrackInfo {
    connected: boolean;
    status: MediaPlayStatus;
    title: string;
    artist: string;
    album: string;
    durationMs: number;
    positionMs: number;
    /** Volume AVRCP (téléphone) = volume utilisateur, 0..100 ; null si firmware trop ancien. */
    volumePct: number | null;
    /** Date.now() à la réception, pour interpoler la position localement. */
    receivedAt: number;
}

export const EMPTY_MEDIA: MediaTrackInfo = {
    connected: false,
    status: MediaPlayStatus.Unknown,
    title: "",
    artist: "",
    album: "",
    durationMs: 0,
    positionMs: 0,
    volumePct: null,
    receivedAt: 0,
};

/** Réponse du firmware à une commande (caractéristique REPLY). */
export interface CommandReply {
    id: number;
    ok: boolean;
    text: string;
    /** true si la commande venait de la console de l'app */
    fromConsole: boolean;
}

/** État de synchronisation app → enceinte. */
export type SyncState = "unsupported" | "synced" | "pending" | "stale";

export function decodeMediaWire(w: Partial<MediaWire>): MediaTrackInfo {
    return {
        connected: w.c === 1,
        status: typeof w.s === "number" ? (w.s as MediaPlayStatus) : MediaPlayStatus.Unknown,
        title: w.t ?? "",
        artist: w.a ?? "",
        album: w.al ?? "",
        durationMs: Number(w.d) || 0,
        positionMs: Number(w.p) || 0,
        volumePct: typeof w.v === "number" ? w.v : null,
        receivedAt: Date.now(),
    };
}

export type DynamicBassParamKey =
    | "sub_freq"
    | "bass_freq"
    | "bass_gain"
    | "out_gain"
    | "harm_drive"
    | "harm_mix"
    | "harm_lo"
    | "harm_hi"
    | "dyn_thresh"
    | "dyn_ratio"
    | "att_ms"
    | "rel_ms";

export interface DynamicBassPreset {
    id: string;
    label: string;
    tag: string;
    desc: string;
    values: Record<DynamicBassParamKey, number>;
}

export const DYNAMIC_BASS_PRESETS: DynamicBassPreset[] = [
    {
        id: "bass_off",
        label: "Neutre (Off)",
        tag: "0 dB · Bypass",
        desc: "Désactive le boost dynamique et les harmoniques.",
        values: {
            sub_freq: 35,
            bass_freq: 90,
            bass_gain: 0.0,
            out_gain: 0.0,
            harm_drive: 1.0,
            harm_mix: 0.0,
            harm_lo: 100,
            harm_hi: 220,
            dyn_thresh: -12.0,
            dyn_ratio: 0.0,
            att_ms: 10.0,
            rel_ms: 150,
        },
    },
    {
        id: "bass_studio",
        label: "Studio Équilibré",
        tag: "+6.0 dB · 95 Hz",
        desc: "Assise naturelle sans dénaturer les médiums.",
        values: {
            sub_freq: 48,
            bass_freq: 95,
            bass_gain: 6.0,
            out_gain: -1.5,
            harm_drive: 2.5,
            harm_mix: 0.35,
            harm_lo: 100,
            harm_hi: 240,
            dyn_thresh: -18.0,
            dyn_ratio: 0.75,
            att_ms: 6.0,
            rel_ms: 140,
        },
    },
    {
        id: "bass_micro",
        label: "Petit HP (Harm.)",
        tag: "+7.5 dB · 2f/3f",
        desc: "Protège sous 62 Hz et renforce les harmoniques.",
        values: {
            sub_freq: 62,
            bass_freq: 115,
            bass_gain: 7.5,
            out_gain: -2.5,
            harm_drive: 3.6,
            harm_mix: 0.55,
            harm_lo: 110,
            harm_hi: 280,
            dyn_thresh: -20.0,
            dyn_ratio: 0.85,
            att_ms: 4.0,
            rel_ms: 110,
        },
    },
    {
        id: "bass_punch",
        label: "Punch & Impact",
        tag: "+8.5 dB · Kick",
        desc: "Attaque plus lente pour laisser claquer la grosse caisse.",
        values: {
            sub_freq: 45,
            bass_freq: 105,
            bass_gain: 8.5,
            out_gain: -3.0,
            harm_drive: 2.8,
            harm_mix: 0.3,
            harm_lo: 95,
            harm_hi: 220,
            dyn_thresh: -16.0,
            dyn_ratio: 0.7,
            att_ms: 18.0,
            rel_ms: 95,
        },
    },
    {
        id: "bass_deep",
        label: "Deep Sub",
        tag: "+10.5 dB · 32 Hz",
        desc: "Extension infrabasse maximale et tenue AGC ferme.",
        values: {
            sub_freq: 32,
            bass_freq: 80,
            bass_gain: 10.5,
            out_gain: -4.5,
            harm_drive: 2.0,
            harm_mix: 0.25,
            harm_lo: 80,
            harm_hi: 190,
            dyn_thresh: -22.0,
            dyn_ratio: 0.85,
            att_ms: 8.0,
            rel_ms: 220,
        },
    },
    {
        id: "bass_night",
        label: "Écoute Nocturne",
        tag: "+9.0 dB · Loudness",
        desc: "Garde des graves pleins même à très faible volume.",
        values: {
            sub_freq: 40,
            bass_freq: 100,
            bass_gain: 9.0,
            out_gain: -2.0,
            harm_drive: 2.2,
            harm_mix: 0.42,
            harm_lo: 90,
            harm_hi: 230,
            dyn_thresh: -28.0,
            dyn_ratio: 0.9,
            att_ms: 10.0,
            rel_ms: 260,
        },
    },
];

export interface VoltiState {
    name: string;
    pots: number;
    src: number;
    act: number;
    codec: string;
    c: CodecHardwareState;
    p: DspParams;
    /** Absent si le firmware ne connaît pas encore les effets d'écoute. */
    x?: number[];
}

export interface SliderDef {
    key: NumericParamKey;
    label: string;
    hint?: string;
    min: number;
    max: number;
    step: number;
    def: number;
    unit: string;
}

export const EQ_PARAMS: SliderDef[] = [
    { key: "eq_bass", label: "Graves (Low-Shelf 120 Hz)", min: -12, max: 12, step: 0.5, def: 0, unit: "dB" },
    { key: "eq_mid", label: "Médiums (Bell 1 kHz)", min: -12, max: 12, step: 0.5, def: 0, unit: "dB" },
    { key: "eq_treble", label: "Aigus (High-Shelf 6.5 kHz)", min: -12, max: 12, step: 0.5, def: 0, unit: "dB" },
];

export const COMFORT_PARAMS: SliderDef[] = [
    { key: "comfort_db", label: "Atténuation d'agressivité", min: 0, max: 9, step: 0.5, def: 4, unit: "dB" },
    { key: "comfort_freq", label: "Fréquence ciblée", min: 2500, max: 5000, step: 50, def: 3500, unit: "Hz" },
];

export const MIX_PARAMS: SliderDef[] = [
    { key: "bt_mix", label: "Niveau Musique (Bluetooth)", min: 0, max: 100, step: 1, def: 100, unit: "%" },
    { key: "aux_mix", label: "Niveau Voix / AUX", min: 0, max: 200, step: 1, def: 100, unit: "%" },
    { key: "echo_mix", label: "Écho Karaoké (Wet)", min: 0, max: 100, step: 1, def: 0, unit: "%" },
    { key: "echo_ms", label: "Délai d'écho", min: 60, max: 250, step: 5, def: 160, unit: "ms" },
];

export const DSP_GROUPS: { title: string; params: SliderDef[] }[] = [
    {
        title: "1. Protection et extraction des graves",
        params: [
            {
                key: "sub_freq",
                label: "Passe-haut subsonique",
                hint: "Coupe les infrabasses inaudibles sous cette fréquence pour protéger le haut-parleur.",
                min: 25,
                max: 90,
                step: 1,
                def: 48,
                unit: "Hz",
            },
            {
                key: "bass_freq",
                label: "Extraction passe-bas",
                hint: "Limite haute de la bande grave analysée et amplifiée par le Dynamic Bass.",
                min: 60,
                max: 160,
                step: 1,
                def: 95,
                unit: "Hz",
            },
            {
                key: "bass_gain",
                label: "Renfort max. du fondamental",
                hint: "Amplification maximale appliquée aux graves à faible/moyen volume avant l'AGC.",
                min: 0,
                max: 12,
                step: 0.1,
                def: 6,
                unit: "dB",
            },
            {
                key: "out_gain",
                label: "Gain avant volume",
                hint: "Atténuation ou gain fixe avant le limiteur final pour garder de la marge numérique.",
                min: -24,
                max: 6,
                step: 0.5,
                def: -1.5,
                unit: "dB",
            },
        ],
    },
    {
        title: "2. Synthèse d'harmoniques (2f/3f)",
        params: [
            {
                key: "harm_drive",
                label: "Saturation harmonique",
                hint: "Pousse la saturation douce qui crée des harmoniques 2f/3f perçues comme des graves.",
                min: 0.5,
                max: 6,
                step: 0.1,
                def: 2.5,
                unit: "×",
            },
            {
                key: "harm_mix",
                label: "Dosage des harmoniques",
                hint: "Dose la proportion d'harmoniques synthétisées réinjectées dans le signal.",
                min: 0,
                max: 1,
                step: 0.01,
                def: 0.35,
                unit: "",
            },
            {
                key: "harm_lo",
                label: "Passe-haut (anti-DC)",
                hint: "Supprime le continu et les très basses fréquences dans les harmoniques générées.",
                min: 70,
                max: 160,
                step: 1,
                def: 100,
                unit: "Hz",
            },
            {
                key: "harm_hi",
                label: "Passe-bas harmoniques",
                hint: "Évite que les harmoniques montent trop haut et colorent le bas-médium.",
                min: 160,
                max: 400,
                step: 5,
                def: 240,
                unit: "Hz",
            },
        ],
    },
    {
        title: "3. Contrôle dynamique (AGC)",
        params: [
            {
                key: "dyn_thresh",
                label: "Seuil dynamique",
                hint: "Niveau de grave à partir duquel le DSP commence à réduire le boost automatiquement.",
                min: -40,
                max: -3,
                step: 0.5,
                def: -18,
                unit: "dBFS",
            },
            {
                key: "dyn_ratio",
                label: "Force compression",
                hint: "Intensité de la réduction automatique du boost lorsque les graves dépassent le seuil.",
                min: 0,
                max: 1,
                step: 0.05,
                def: 0.75,
                unit: "",
            },
            {
                key: "att_ms",
                label: "Attaque enveloppe",
                hint: "Vitesse de réaction à la montée des basses (court = contrôle rapide, long = plus d'impact).",
                min: 1,
                max: 50,
                step: 0.5,
                def: 6,
                unit: "ms",
            },
            {
                key: "rel_ms",
                label: "Relâchement env.",
                hint: "Temps de retour du boost à la normale après un coup de basse.",
                min: 30,
                max: 500,
                step: 5,
                def: 140,
                unit: "ms",
            },
        ],
    },
];

export const DEFAULT_STATE: VoltiState = {
    name: "Volti",
    pots: 0,
    src: 0,
    act: 0,
    codec: "es8388",
    c: { in: 0, pga: 0, out: 0, vol: 85, m: 0, mb: 0 },
    p: {
        bypass: 0,
        comfort: 0,
        mic_hpf: 1,
        master_vol: 80,
        eq_bass: 0,
        eq_mid: 0,
        eq_treble: 0,
        comfort_db: 4,
        comfort_freq: 3500,
        bt_mix: 100,
        aux_mix: 100,
        echo_mix: 0,
        echo_ms: 160,
        sub_freq: 48,
        bass_freq: 95,
        bass_gain: 6,
        out_gain: -1.5,
        harm_drive: 2.5,
        harm_mix: 0.35,
        harm_lo: 100,
        harm_hi: 240,
        dyn_thresh: -18,
        dyn_ratio: 0.75,
        att_ms: 6,
        rel_ms: 140,
        loudness: 0,
        night: 0,
        voice: 0,
        width: 100,
        xover: 0,
        xo_freq: 2000,
        xo_delay: 0,
    },
};