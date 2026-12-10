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

/** Profils d'usine (commande `preset <id>` du firmware). */
export const FACTORY_PROFILES: { id: string; label: string; hint: string }[] = [
    { id: "flat", label: "Neutre", hint: "Réponse linéaire" },
    { id: "bookshelf", label: "Salon", hint: "Équilibré" },
    { id: "small_spk", label: "Compact", hint: "Petite pièce" },
    { id: "deep_club", label: "Club", hint: "Graves profonds" },
    { id: "relax", label: "Doux", hint: "Écoute longue" },
    { id: "karaoke", label: "Karaoké", hint: "Voix + écho" },
];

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
