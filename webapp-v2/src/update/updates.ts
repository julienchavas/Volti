// Mises à jour : manifeste GitHub Releases, comparaison de versions, téléchargement firmware.
// Contrat complet : docs/OTA.md.
import { Capacitor, CapacitorHttp } from "@capacitor/core";

declare const __APP_VERSION__: string;
declare const __APP_BUILD__: string;

export const APP_VERSION: string = typeof __APP_VERSION__ === "string" ? __APP_VERSION__ : "0.0.0";
/** Date de compilation (« 15/12 02:40 ») : distingue deux APK de même version. */
export const APP_BUILD: string = typeof __APP_BUILD__ === "string" ? __APP_BUILD__ : "";
export const OTA_UUID = "a2d0000a-5a3c-4f2e-9b10-1234567890ab";
export const MANIFEST_URL = "https://github.com/julienchavas/Volti/releases/latest/download/manifest.json";
export const RELEASES_PAGE = "https://github.com/julienchavas/Volti/releases/latest";

const CACHE_KEY = "volti_v2_manifest";
/** Vérification automatique au plus toutes les 12 h. */
export const CHECK_INTERVAL_MS = 12 * 3600 * 1000;

export interface FwBuild {
    url: string;
    size: number;
    sha256: string;
}

export interface Manifest {
    schema: number;
    fw: { version: string; proto: number; date?: string; minApp?: string; notes?: string[]; builds: Record<string, FwBuild> };
    app: { version: string; code?: number; date?: string; minFw?: string; notes?: string[]; url?: string; page?: string };
}

/** Identité de l'enceinte lue sur CHAR_OTA (null = firmware sans OTA). */
export interface DeviceFw {
    fw: string;
    chip: string;
    hw: number;
    proto: number;
    idf?: string;
    part?: string;
    max: number;
}

export interface OtaWire {
    fw?: string;
    chip?: string;
    hw?: number;
    proto?: number;
    idf?: string;
    part?: string;
    max?: number;
    st?: number;
    off?: number;
    sz?: number;
    err?: number;
}

export const OTA_ERRORS: Record<number, string> = {
    1: "Fichier trop gros pour l'enceinte",
    2: "Fichier corrompu (empreinte différente)",
    3: "Ce logiciel n'est pas fait pour cette enceinte",
    4: "Erreur d'écriture dans l'enceinte",
    5: "L'enceinte n'a plus reçu de données",
    6: "L'enceinte est occupée, réessayez",
    7: "Mise à jour annulée",
};

export function decodeDeviceFw(w: OtaWire): DeviceFw | null {
    if (typeof w.fw !== "string") return null;
    return {
        fw: w.fw,
        chip: w.chip ?? "esp32",
        hw: Number(w.hw ?? 1),
        proto: Number(w.proto ?? 0),
        idf: w.idf,
        part: w.part,
        max: Number(w.max ?? 0),
    };
}

/** Clé de build du manifeste : "<chip>-r<hw>". */
export const buildKey = (d: DeviceFw) => `${d.chip}-r${d.hw}`;

/** Compare deux versions SemVer ; une pré-version (-beta) est inférieure à la version finale. */
export function compareVersions(a: string, b: string): number {
    const parse = (s: string) => {
        const [core, pre] = s.replace(/^v/, "").split("-", 2);
        return { n: core.split(".").map((x) => Number(x) || 0), pre: pre ?? "" };
    };
    const x = parse(a);
    const y = parse(b);
    for (let i = 0; i < 3; i++) {
        const d = (x.n[i] ?? 0) - (y.n[i] ?? 0);
        if (d) return Math.sign(d);
    }
    if (x.pre === y.pre) return 0;
    if (!x.pre) return 1;
    if (!y.pre) return -1;
    return x.pre < y.pre ? -1 : 1;
}

export const isNewer = (candidate: string | undefined, current: string | undefined) =>
    Boolean(candidate && current && compareVersions(candidate, current) > 0);

function isManifest(m: unknown): m is Manifest {
    const x = m as Manifest;
    return Boolean(x && typeof x === "object" && x.fw?.version && x.fw.builds && x.app?.version);
}

export interface CachedManifest {
    manifest: Manifest;
    checkedAt: number;
}

export function loadCachedManifest(): CachedManifest | null {
    try {
        const raw = localStorage.getItem(CACHE_KEY);
        const c = raw ? (JSON.parse(raw) as CachedManifest) : null;
        return c && isManifest(c.manifest) ? c : null;
    } catch {
        return null;
    }
}

function saveCachedManifest(c: CachedManifest): void {
    try {
        localStorage.setItem(CACHE_KEY, JSON.stringify(c));
    } catch {
        /* stockage indisponible */
    }
}

/**
 * Lit le manifeste. Dans l'APK, CapacitorHttp passe par la pile native (pas de CORS :
 * github.com redirige vers un domaine de stockage sans en-têtes CORS). Dans un navigateur,
 * la lecture peut donc échouer : l'import manuel d'un .bin reste possible.
 */
export async function fetchManifest(): Promise<CachedManifest> {
    let data: unknown;
    if (Capacitor.isNativePlatform()) {
        const res = await CapacitorHttp.get({ url: MANIFEST_URL, responseType: "json", headers: { "Cache-Control": "no-cache" } });
        if (res.status !== 200) throw new Error(res.status === 404 ? "Aucune version publiée pour l'instant" : `Serveur indisponible (${res.status})`);
        data = typeof res.data === "string" ? JSON.parse(res.data) : res.data;
    } else {
        const res = await fetch(MANIFEST_URL, { cache: "no-store" });
        if (!res.ok) throw new Error(res.status === 404 ? "Aucune version publiée pour l'instant" : `Serveur indisponible (${res.status})`);
        data = await res.json();
    }
    if (!isManifest(data)) throw new Error("Fichier de version illisible");
    const c = { manifest: data, checkedAt: Date.now() };
    saveCachedManifest(c);
    return c;
}

function base64ToBytes(b64: string): Uint8Array {
    const bin = atob(b64);
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
}

/** Télécharge un binaire firmware et vérifie sa taille et son empreinte. */
export async function downloadFirmware(build: FwBuild): Promise<Uint8Array> {
    let bytes: Uint8Array;
    if (Capacitor.isNativePlatform()) {
        const res = await CapacitorHttp.get({ url: build.url, responseType: "arraybuffer" });
        if (res.status !== 200) throw new Error(`Téléchargement impossible (${res.status})`);
        bytes = typeof res.data === "string" ? base64ToBytes(res.data) : new Uint8Array(res.data as ArrayBuffer);
    } else {
        const res = await fetch(build.url);
        if (!res.ok) throw new Error(`Téléchargement impossible (${res.status})`);
        bytes = new Uint8Array(await res.arrayBuffer());
    }
    if (bytes.length !== build.size) throw new Error("Téléchargement incomplet");
    if ((await sha256Hex(bytes)) !== build.sha256.toLowerCase()) throw new Error("Fichier corrompu (empreinte différente)");
    return bytes;
}

export async function sha256Hex(bytes: Uint8Array): Promise<string> {
    const digest = await crypto.subtle.digest("SHA-256", bytes as BufferSource);
    return Array.from(new Uint8Array(digest), (b) => b.toString(16).padStart(2, "0")).join("");
}

/** Image ESP32 valide : octet magique 0xE9 en tête. */
export const looksLikeEspImage = (bytes: Uint8Array) => bytes.length > 1024 && bytes[0] === 0xe9;

/** Ouvre une page dans le navigateur du téléphone (Capacitor ouvre les URL externes hors de l'app). */
export function openExternal(url: string): void {
    window.open(url, "_blank", "noopener");
}

export const formatSize = (n: number) => (n >= 1048576 ? `${(n / 1048576).toFixed(2).replace(".", ",")} Mo` : `${Math.round(n / 1024)} Ko`);

/** Manifeste fictif du mode démo. */
export const DEMO_MANIFEST: Manifest = {
    schema: 1,
    fw: {
        version: "1.3.0",
        proto: 1,
        date: "2026-12-12",
        minApp: "2.0.0-alpha",
        notes: ["Projecteurs DMX512 et lyres", "Bandeau LED réactif à la musique", "Démarrage plus rapide"],
        builds: { "esp32-r1": { url: "", size: 1_228_800, sha256: "" } },
    },
    app: {
        version: "2.1.0",
        code: 20100,
        date: "2026-12-12",
        minFw: "1.2.0",
        notes: ["Page Mise à jour", "Corrections d'affichage"],
        page: RELEASES_PAGE,
    },
};

export const DEMO_DEVICE: DeviceFw = { fw: "1.2.0", chip: "esp32", hw: 1, proto: 1, idf: "v6.1.1", part: "ota_0", max: 1_572_864 };
