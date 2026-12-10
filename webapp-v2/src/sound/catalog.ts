// Catalogue des libellés grand public (100 % FR) et emplacements des fonctions à venir.

/**
 * Modes du moteur de graves (Dynamic Bass : extraction, harmoniques 2f/3f, AGC).
 * `id` = id du preset dans DYNAMIC_BASS_PRESETS ; `short` = 1 ligne (mode simple),
 * `long` = explication complète (mode Expert, complétée par les valeurs réelles).
 */
export const BASS_MODES: { id: string; label: string; short: string; long: string }[] = [
    {
        id: "bass_off",
        label: "Off",
        short: "Aucun renfort : le grave d'origine.",
        long: "Moteur au repos : ni boost, ni harmoniques, ni compression. Seul le filtre de protection subsonique reste actif.",
    },
    {
        id: "bass_studio",
        label: "Naturel",
        short: "Une assise discrète, médiums intacts.",
        long: "Boost modéré sous 95 Hz avec un peu d'harmoniques. L'AGC réduit le renfort dès que le morceau est déjà chargé en grave : le rendu reste neutre à fort volume.",
    },
    {
        id: "bass_punch",
        label: "Punch",
        short: "La grosse caisse qui claque.",
        long: "Attaque d'enveloppe lente : l'AGC laisse passer le transitoire du kick avant de réduire le boost, puis relâche vite. Idéal pour les musiques rythmées.",
    },
    {
        id: "bass_micro",
        label: "Petit HP",
        short: "Des graves suggérés, sans forcer le HP.",
        long: "Coupe sous 62 Hz pour protéger le haut-parleur et recrée la sensation de grave par harmoniques 2f/3f (effet psycho-acoustique) : l'oreille reconstitue la fondamentale absente.",
    },
    {
        id: "bass_deep",
        label: "Profond",
        short: "Infrabasses étendues au maximum.",
        long: "Coupure descendue à 32 Hz et boost le plus élevé. L'AGC tient fermement le niveau pour éviter la saturation : à réserver aux enceintes capables de descendre bas.",
    },
    {
        id: "bass_night",
        label: "Nuit",
        short: "Des graves pleins, même tout bas.",
        long: "Loudness : seuil d'AGC très bas, le boost est maximal à faible volume puis s'efface quand on monte. Compense la perte de sensibilité de l'oreille dans le grave à bas niveau.",
    },
];

/** Ordre des 25 paramètres du firmware (ParamId, main/params/dsp_params.cpp). */
export const FW_PARAM_ORDER = [
    "bypass", "sub_freq", "bass_freq", "bass_gain", "harm_drive", "harm_mix", "harm_lo", "harm_hi",
    "dyn_thresh", "dyn_ratio", "att_ms", "rel_ms", "out_gain", "eq_bass", "eq_mid", "eq_treble",
    "comfort", "comfort_db", "comfort_freq", "master_vol", "bt_mix", "aux_mix", "mic_hpf", "echo_mix", "echo_ms",
] as const;

/**
 * Profils d'usine (commande `preset <id>`). `values` = copie conforme de kPresets
 * (dsp_params.cpp) : à garder synchronisée si le firmware change. Le firmware conserve
 * master_vol, et les réglages karaoké (bt_mix…echo_ms) sauf pour le preset karaoke.
 */
export const FACTORY_PROFILES: { id: string; label: string; hint: string; values: number[] }[] = [
    { id: "flat", label: "Neutre", hint: "Réponse linéaire",
      values: [0, 30, 85, 0, 1, 0, 90, 220, -18, 0, 6, 140, 0, 0, 0, 0, 0, 4, 3500, 80, 100, 100, 1, 0, 160] },
    { id: "bookshelf", label: "Salon", hint: "Équilibré",
      values: [0, 45, 95, 6.5, 2.4, 0.32, 95, 230, -17, 0.7, 6, 150, -1.5, 1, 0, 0, 0, 4, 3500, 80, 100, 100, 1, 0, 160] },
    { id: "small_spk", label: "Compact", hint: "Petite pièce",
      values: [0, 58, 105, 5.5, 3.2, 0.5, 110, 260, -20, 0.85, 5, 130, -2, 2, 0.5, 1, 0, 4, 3500, 80, 100, 100, 1, 0, 160] },
    { id: "deep_club", label: "Club", hint: "Graves profonds",
      values: [0, 36, 100, 9.5, 3, 0.4, 90, 240, -15, 0.8, 4, 160, -3, 3.5, -1, 1.5, 0, 4, 3500, 80, 100, 100, 1, 0, 160] },
    { id: "relax", label: "Doux", hint: "Écoute longue",
      values: [0, 42, 90, 4.5, 2, 0.25, 95, 220, -20, 0.75, 8, 160, -1.5, 2, -0.5, -1.5, 1, 5, 3500, 80, 100, 100, 1, 0, 160] },
    { id: "karaoke", label: "Karaoké", hint: "Voix + écho",
      values: [0, 45, 95, 5, 2.2, 0.3, 95, 230, -17, 0.7, 6, 150, -1.5, 0.5, -1, 0, 0, 4, 3500, 80, 75, 120, 1, 28, 165] },
];

/** Paramètres réellement modifiés par un profil d'usine (cf. applyPreset du firmware). */
export function factoryProfileParams(id: string): Record<string, number> | null {
    const prof = FACTORY_PROFILES.find((p) => p.id === id);
    if (!prof) return null;
    const keep = id === "karaoke" ? ["master_vol"] : ["master_vol", "bt_mix", "aux_mix", "mic_hpf", "echo_mix", "echo_ms"];
    const out: Record<string, number> = {};
    FW_PARAM_ORDER.forEach((k, i) => {
        if (!keep.includes(k)) out[k] = prof.values[i];
    });
    return out;
}

export const SOURCES: { mode: string; label: string }[] = [
    { mode: "auto", label: "Auto" },
    { mode: "bt", label: "Bluetooth" },
    { mode: "aux", label: "AUX" },
    { mode: "mix", label: "Mix" },
];

export const ACTIVE_SOURCE = ["En veille", "Bluetooth", "Entrée AUX", "Bluetooth + AUX"];

export type FutureId =
    | "wizard"
    | "autoCal"
    | "loudness"
    | "sourceProfiles"
    | "meters"
    | "share"
    | "speakerProfiles"
    | "voiceRemoval"
    | "ducking"
    | "antiFeedback"
    | "ledStatus"
    | "ledFx"
    | "standby"
    | "sounds"
    | "multi"
    | "ota"
    | "security";

/**
 * Fonctions prévues (TODO de CONTEXT.md). Chaque écran réserve leur emplacement
 * via <SoonRow id=…/> : il suffira de remplacer la ligne par le vrai réglage.
 */
export const FUTURE: Record<FutureId, { title: string; desc: string }> = {
    wizard: { title: "Assistant de configuration", desc: "Nom, emplacement et calibration en 3 étapes" },
    autoCal: { title: "Calibration de la pièce", desc: "Mesure automatique avec le micro du téléphone" },
    loudness: { title: "Loudness automatique", desc: "Corps sonore préservé à faible volume" },
    sourceProfiles: { title: "Profil par source", desc: "Un profil différent par téléphone ou pour l'AUX" },
    meters: { title: "Indicateurs en direct", desc: "Niveau, limiteur, graves et spectre" },
    share: { title: "Partager un profil", desc: "Par QR code ou par lien" },
    speakerProfiles: { title: "Profils dans l'enceinte", desc: "Retrouvez vos profils sur tous vos téléphones" },
    voiceRemoval: { title: "Suppression de voix", desc: "Retire la voix du morceau pour chanter dessus" },
    ducking: { title: "Baisse auto de la musique", desc: "La musique s'efface quand vous chantez" },
    antiFeedback: { title: "Anti-larsen", desc: "Coupe automatiquement les sifflements du micro" },
    ledStatus: { title: "Témoin lumineux", desc: "LED d'état : connexion, source, veille" },
    ledFx: { title: "Animation lumineuse", desc: "Bandeau LED qui suit la musique" },
    standby: { title: "Veille automatique", desc: "Extinction après une période sans son" },
    sounds: { title: "Sons de l'enceinte", desc: "Signal de démarrage et de connexion" },
    multi: { title: "Plusieurs enceintes", desc: "Régler plusieurs Volti en même temps" },
    ota: { title: "Mise à jour de l'enceinte", desc: "Nouveau logiciel par Bluetooth" },
    security: { title: "Code d'accès", desc: "Protéger les réglages par un code" },
};

/** Libellé de la section Graves quand aucun mode ne correspond (graves d'un profil d'usine ou réglage libre). */
export function bassFallback(activeProfile: string | null): { label: string; desc: string } {
    const f = activeProfile?.startsWith("factory:") ? FACTORY_PROFILES.find((p) => `factory:${p.id}` === activeProfile) : null;
    return f
        ? { label: `Profil ${f.label}`, desc: `Graves définis par le profil « ${f.label} »` }
        : { label: "Personnalisé", desc: "Réglages manuels du moteur" };
}
