import { useEffect, useRef, useState } from "preact/hooks";
import { Capacitor } from "@capacitor/core";
import type { VoltiBleClient } from "../ble/voltiBle";
import { OTA_IDLE, OtaProgress, OtaSession } from "./otaTransfer";
import {
    APP_VERSION,
    CHECK_INTERVAL_MS,
    DEMO_DEVICE,
    DEMO_MANIFEST,
    DeviceFw,
    Manifest,
    OtaWire,
    buildKey,
    decodeDeviceFw,
    downloadFirmware,
    fetchManifest,
    isNewer,
    loadCachedManifest,
    looksLikeEspImage,
    sha256Hex,
} from "./updates";

const PENDING_KEY = "volti_v2_ota_pending";

/**
 * Mises à jour : vérification du manifeste GitHub, identité du firmware (CHAR_OTA),
 * envoi d'une image par BLE, rappel de mise à jour de l'app.
 */
export function useUpdates(
    client: VoltiBleClient,
    connected: boolean,
    demo: boolean,
    toast: (text: string, kind?: "error" | "info") => void,
    log: (msg: string) => void
) {
    const cached = loadCachedManifest();
    const [manifest, setManifest] = useState<Manifest | null>(cached?.manifest ?? null);
    const [checkedAt, setCheckedAt] = useState(cached?.checkedAt ?? 0);
    const [checking, setChecking] = useState(false);
    const [checkError, setCheckError] = useState<string | null>(null);
    const [deviceFw, setDeviceFw] = useState<DeviceFw | null>(null);
    /** null = inconnu, false = firmware sans CHAR_OTA. */
    const [otaSupport, setOtaSupport] = useState<boolean | null>(null);
    const [demoFw, setDemoFw] = useState<DeviceFw>(DEMO_DEVICE);
    const [ota, setOta] = useState<OtaProgress>(OTA_IDLE);
    const session = useRef<OtaSession | null>(null);
    const demoTimer = useRef<number | null>(null);

    const isDemo = demo && !connected;

    useEffect(() => {
        client.setOtaListener((data) => {
            if (data === null) {
                setOtaSupport(false);
                setDeviceFw(null);
                return;
            }
            setOtaSupport(true);
            const w = data as OtaWire;
            const d = decodeDeviceFw(w);
            if (d) setDeviceFw(d);
            session.current?.feed(w);
        });
        return () => client.setOtaListener(null);
    }, [client]);

    // À la reconnexion après une mise à jour : confirmer la nouvelle version (ou le retour arrière)
    useEffect(() => {
        if (!connected || !deviceFw) return;
        let pending: string | null = null;
        try {
            pending = localStorage.getItem(PENDING_KEY);
            localStorage.removeItem(PENDING_KEY);
        } catch {
            /* stockage indisponible */
        }
        if (!pending) return;
        setOta(OTA_IDLE);
        if (pending === "local" || deviceFw.fw === pending) toast(`Enceinte à jour · version ${deviceFw.fw}`);
        else toast(`L'enceinte est revenue à la version ${deviceFw.fw}`, "error");
    }, [connected, deviceFw?.fw]);

    useEffect(() => {
        if (!connected) {
            setDeviceFw(null);
            setOtaSupport(null);
        }
    }, [connected]);

    const check = async (manual: boolean) => {
        if (checking) return;
        setChecking(true);
        setCheckError(null);
        try {
            if (isDemo) {
                await new Promise((r) => window.setTimeout(r, 700));
                setCheckedAt(Date.now());
                return;
            }
            const c = await fetchManifest();
            setManifest(c.manifest);
            setCheckedAt(c.checkedAt);
        } catch (e) {
            const msg = e instanceof Error ? e.message : String(e);
            const text = /fetch|network|load failed/i.test(msg) ? "Pas d'accès à Internet" : msg;
            setCheckError(text);
            if (manual) toast(text, "error");
        } finally {
            setChecking(false);
        }
    };

    // Vérification automatique discrète (au plus toutes les 12 h) à l'ouverture de la session
    useEffect(() => {
        if ((connected || demo) && Date.now() - checkedAt > CHECK_INTERVAL_MS) void check(false);
    }, [connected, demo]);

    const device = isDemo ? demoFw : deviceFw;
    const man = isDemo ? DEMO_MANIFEST : manifest;
    const fwBuild = device && man ? man.fw.builds[buildKey(device)] ?? null : null;
    const fwAvailable = Boolean(device && fwBuild && man && isNewer(man.fw.version, device.fw));
    const fwNeedsApp = Boolean(man?.fw.minApp && isNewer(man.fw.minApp, APP_VERSION));
    /** L'APK ne se met pas à jour seule ; la PWA, si (service worker). */
    const appAvailable = Boolean(man && (Capacitor.isNativePlatform() || isDemo) && isNewer(man.app.version, APP_VERSION));
    const appTooOldForDevice = Boolean(device && man?.app.minFw && isNewer(man.app.minFw, device.fw));
    const busy = ota.phase !== "idle" && ota.phase !== "error" && ota.phase !== "reboot";

    const savePending = (version: string) => {
        try {
            localStorage.setItem(PENDING_KEY, version);
        } catch {
            /* stockage indisponible */
        }
    };

    const runDemo = () => {
        const total = fwBuild?.size ?? 1_200_000;
        const version = man?.fw.version ?? "1.3.0";
        const startedAt = Date.now();
        let t = 0;
        demoTimer.current = window.setInterval(() => {
            t += 100;
            if (t < 900) setOta({ phase: "download", sent: 0, total, version, startedAt });
            else if (t < 1400) setOta({ phase: "prepare", sent: 0, total, version, startedAt });
            else if (t < 7400) setOta({ phase: "send", sent: Math.round((total * (t - 1400)) / 6000), total, version, startedAt });
            else if (t < 8600) setOta({ phase: "verify", sent: total, total, version, startedAt });
            else {
                window.clearInterval(demoTimer.current ?? undefined);
                demoTimer.current = null;
                setOta({ phase: "reboot", sent: total, total, version, startedAt });
                window.setTimeout(() => {
                    setDemoFw((d) => ({ ...d, fw: version, part: d.part === "ota_0" ? "ota_1" : "ota_0" }));
                    setOta(OTA_IDLE);
                    toast(`Enceinte à jour · version ${version}`);
                }, 2500);
            }
        }, 100);
    };

    /** Lance la mise à jour : depuis le manifeste, ou depuis un fichier .bin choisi (Expert). */
    const startFirmwareUpdate = async (file?: File) => {
        if (busy) return;
        if (isDemo) {
            log(`[démo] mise à jour ${file ? file.name : man?.fw.version}`);
            runDemo();
            return;
        }
        if (!connected || !deviceFw) return;
        const version = file ? "local" : man?.fw.version ?? "";
        try {
            let image: Uint8Array;
            let sha: string;
            if (file) {
                image = new Uint8Array(await file.arrayBuffer());
                if (!looksLikeEspImage(image)) throw new Error("Ce fichier n'est pas un firmware ESP32 (.bin)");
                sha = await sha256Hex(image);
            } else {
                if (!fwBuild) throw new Error("Aucun firmware publié pour cette enceinte");
                setOta({ phase: "download", sent: 0, total: fwBuild.size, version, startedAt: Date.now() });
                image = await downloadFirmware(fwBuild);
                sha = fwBuild.sha256.toLowerCase();
            }
            if (deviceFw.max > 0 && image.length > deviceFw.max) throw new Error("Fichier trop gros pour l'enceinte");

            const s = new OtaSession({
                send: (cmd) => client.sendCommand(cmd),
                writePacket: (p) => client.writeOtaPacket(p),
                chunkSize: () => client.otaChunkSize(),
            });
            session.current = s;
            savePending(version);
            log(`Mise à jour firmware ${version} : ${image.length} octets`);
            await s.run(image, sha, version, setOta);
            toast("Installation terminée, l'enceinte redémarre");
        } catch (e) {
            try {
                localStorage.removeItem(PENDING_KEY);
            } catch {
                /* stockage indisponible */
            }
            const msg = e instanceof Error ? e.message : String(e);
            setOta((prev) => ({ ...prev, phase: "error", error: msg }));
            log(`Mise à jour échouée : ${msg}`);
        } finally {
            session.current = null;
        }
    };

    const cancelOta = () => {
        if (demoTimer.current !== null) {
            window.clearInterval(demoTimer.current);
            demoTimer.current = null;
            setOta({ ...OTA_IDLE });
            return;
        }
        session.current?.abort();
    };

    const dismissOta = () => setOta(OTA_IDLE);

    return {
        appVersion: APP_VERSION,
        manifest: man,
        checkedAt,
        checking,
        checkError,
        device,
        /** false = firmware trop ancien pour la mise à jour Bluetooth. */
        otaSupported: isDemo ? true : otaSupport,
        fwBuild,
        fwAvailable,
        fwNeedsApp,
        appAvailable,
        appTooOldForDevice,
        ota,
        busy,
        checkUpdates: () => check(true),
        startFirmwareUpdate,
        cancelOta,
        dismissOta,
    };
}

export type Updates = ReturnType<typeof useUpdates>;
