import { Capacitor, registerPlugin } from "@capacitor/core";

interface NativeMic {
    type: number;
    address: string;
    description: string;
    location: number;
    /** Paires [fréquence Hz, niveau dB] fournies par le fabricant (souvent vide). */
    response: [number, number][];
}

const MicInfo = registerPlugin<{ getMicrophones(): Promise<{ mics: NativeMic[] }> }>("MicInfo");
const TYPE_BUILTIN_MIC = 15; // AudioDeviceInfo.TYPE_BUILTIN_MIC

export interface PhoneMic {
    name: string;
    points: [number, number][];
}

/** Courbe du micro principal du téléphone (APK Android 9+), `null` si le fabricant ne la fournit pas. */
export async function phoneMicResponse(): Promise<PhoneMic | null> {
    if (Capacitor.getPlatform() !== "android") return null;
    try {
        const { mics } = await MicInfo.getMicrophones();
        const known = mics.filter((m) => m.type === TYPE_BUILTIN_MIC && m.response.length >= 2);
        // shortcut: on suppose que la WebView enregistre avec le micro du bas (micro par défaut des téléphones) ;
        // passer par AudioRecord.getActiveMicrophones() si un modèle utilise un autre micro.
        const mic = known.find((m) => /bottom/i.test(m.address)) ?? known[0];
        return mic ? { name: mic.description || mic.address || "micro intégré", points: mic.response } : null;
    } catch {
        return null;
    }
}
