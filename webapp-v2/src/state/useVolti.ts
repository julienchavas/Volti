import { useEffect, useMemo, useRef, useState } from "preact/hooks";
import { FACTORY_PROFILES, factoryProfileParams } from "../sound/catalog";
import { VoltiBleClient } from "../ble/voltiBle";
import { parseRewFilters } from "../dsp/rewParser";
import { BatteryChemId, BatteryState, DEFAULT_BATTERY, decodeBattery, withPack } from "../battery/battery";
import { useUpdates } from "../update/useUpdates";
import {
    DEFAULT_DMX,
    DEFAULT_LED,
    DmxFixture,
    DmxState,
    DMX_MH_MODES,
    LedModeId,
    LedState,
    decodeDmx,
    decodeLed,
    formatFixCmd,
} from "../lights/lights";
import {
    DEFAULT_PEQ15_BANDS,
    DEFAULT_STATE,
    DYNAMIC_BASS_PRESETS,
    DynamicBassParamKey,
    EMPTY_MEDIA,
    EqMode,
    FlagParamKey,
    fxFromWire,
    FX_KEYS,
    MediaCommand,
    MediaPlayStatus,
    MediaTrackInfo,
    MeterListener,
    NumericParamKey,
    PeqBand,
    SyncState,
    VoltiState,
    WIRING_KEYS,
} from "../types/volti";

export type PeqBank = "eq" | "cal";
/** Sons système (commande `sound`) : `undefined` = en lecture, `null` = firmware sans sons. */
export interface SoundState {
    on: boolean;
    vol: number;
}
export const SYSTEM_SOUNDS = [
    ["boot", "Démarrage"],
    ["connect", "Connexion"],
    ["disconnect", "Déconnexion"],
    ["pair", "Appairage"],
    ["shutdown", "Arrêt"],
] as const;
export type FlagKey = FlagParamKey;

export interface Toast {
    id: number;
    text: string;
    kind: "error" | "info";
}

export interface UserProfile {
    name: string;
    createdAt: string;
    params: Record<string, number>;
}

const PROFILES_KEY = "volti_v2_profiles";
const EXPERT_KEY = "volti_v2_expert";
const PEQ15_KEY = "volti_v2_peq15";

function loadJson<T>(key: string, fallback: T): T {
    try {
        const raw = localStorage.getItem(key);
        return raw ? (JSON.parse(raw) as T) : fallback;
    } catch {
        return fallback;
    }
}

function saveJson(key: string, value: unknown): void {
    try {
        localStorage.setItem(key, JSON.stringify(value));
    } catch {
        /* stockage indisponible */
    }
}

const freshBands = () => DEFAULT_PEQ15_BANDS.map((b) => ({ ...b }));

const formatPeqCmd = (bank: PeqBank, b: PeqBand) =>
    `peq ${bank} ${b.id} ${b.type} ${b.freq.toFixed(1)} ${b.gain.toFixed(2)} ${b.q.toFixed(2)} ${b.enabled ? 1 : 0}`;

/** Paramètres liés au "son" : les modifier invalide le profil affiché comme actif. */
const SOUND_KEYS = new Set<string>([
    "eq_bass", "eq_mid", "eq_treble", "comfort_db", "comfort_freq",
    "sub_freq", "bass_freq", "bass_gain", "out_gain", "harm_drive", "harm_mix",
    "harm_lo", "harm_hi", "dyn_thresh", "dyn_ratio", "att_ms", "rel_ms",
]);

/**
 * État et actions de l'application : connexion BLE, état DSP, média AVRCP,
 * synchronisation, profils. Les écrans ne parlent qu'à cette API.
 */
export function useVolti() {
    const [state, setState] = useState<VoltiState>(DEFAULT_STATE);
    const [connected, setConnected] = useState(false);
    const [demo, setDemo] = useState(false);
    const [media, setMedia] = useState<MediaTrackInfo>(EMPTY_MEDIA);
    const [sync, setSync] = useState<SyncState>("unsupported");
    const [toasts, setToasts] = useState<Toast[]>([]);
    const [logs, setLogs] = useState<string[]>([]);
    const [demoVolume, setDemoVolume] = useState(45);
    const [expert, setExpertState] = useState<boolean>(() => loadJson(EXPERT_KEY, false));
    const [eqMode, setEqModeState] = useState<EqMode>("simple");
    const [peqBands, setPeqBands] = useState<PeqBand[]>(() => {
        const saved = loadJson<PeqBand[] | null>(PEQ15_KEY, null);
        return Array.isArray(saved) && saved.length === 15 ? saved : freshBands();
    });
    const [calEnabled, setCalEnabledState] = useState(false);
    const [calBands, setCalBands] = useState<PeqBand[]>(freshBands);
    const [profiles, setProfiles] = useState<UserProfile[]>(() => loadJson(PROFILES_KEY, []));
    const [comparing, setComparing] = useState(false);
    const [led, setLedState] = useState<LedState>(DEFAULT_LED);
    const [dmx, setDmxState] = useState<DmxState>(DEFAULT_DMX);
    /** null = inconnu, false = firmware sans la caractéristique. */
    const [lightSupport, setLightSupport] = useState<{ led: boolean | null; dmx: boolean | null }>({ led: null, dmx: null });
    const lastLedMode = useRef<LedModeId>("status");
    /** null = inconnue ou firmware sans suivi de batterie. */
    const [battery, setBatteryState] = useState<BatteryState | null>(null);
    const batteryTimer = useRef<number | undefined>(undefined);
    const toastSeq = useRef(0);

    const log = (msg: string) => {
        const ts = new Date().toLocaleTimeString();
        setLogs((prev) => [...prev.slice(-150), `[${ts}] ${msg}`]);
    };

    const toast = (text: string, kind: Toast["kind"] = "info") => {
        const id = ++toastSeq.current;
        setToasts((prev) => [...prev.slice(-2), { id, text, kind }]);
        window.setTimeout(() => setToasts((prev) => prev.filter((t) => t.id !== id)), 4200);
    };

    const [sound, setSound] = useState<SoundState | null | undefined>(undefined);
    const [serial, setSerial] = useState<string | null | undefined>(undefined);
    // Questions posées à la connexion ; un ancien firmware répond « unknown command », dans l'ordre
    const probes = useRef<("sound" | "serial")[]>([]);

    const client = useMemo(() => {
        let ref: VoltiBleClient;
        ref = new VoltiBleClient(
            (incoming) =>
                setState((prev) => ({
                    ...prev,
                    ...incoming,
                    c: incoming.c ? { ...prev.c, ...incoming.c } : prev.c,
                    p: incoming.p ? { ...prev.p, ...incoming.p, ...fxFromWire(incoming.x) } : prev.p,
                })),
            (isConn) => {
                setConnected(isConn);
                if (!isConn) {
                    window.clearTimeout(batteryTimer.current);
                    setBatteryState(null);
                    return;
                }
                setDemo(false);
                setSound(undefined);
                setSerial(undefined);
                probes.current = ["sound", "serial"];
                ref.sendCommand("sound");
                ref.sendCommand("serial");
                void ref.readPeqState().then((peq) => {
                    if (!peq) return;
                    setCalEnabledState(peq.calEnabled);
                    setEqModeState(peq.eqMode);
                    setCalBands(peq.calBands);
                    setPeqBands(peq.userBands);
                });
            },
            log
        );
        return ref;
    }, []);

    useEffect(() => {
        client.setMediaListener(setMedia);
        client.setSyncListener(setSync);
        client.setLightListener((kind, data) => {
            setLightSupport((prev) => ({ ...prev, [kind]: data !== null }));
            if (data === null) return;
            if (kind === "led") setLedState((prev) => decodeLed(data as never, prev));
            else setDmxState((prev) => decodeDmx(data as never, prev));
        });
        client.setBatteryListener((data) => setBatteryState(data === null ? null : decodeBattery(data as never)));
        client.setReplyListener((reply) => {
            const snd = /^sound: (ON|OFF) vol=(\d+)%/.exec(reply.text);
            const sn = /^serial: (none|[0-9A-F]{8})/.exec(reply.text);
            if (snd) {
                probes.current = probes.current.filter((p) => p !== "sound");
                setSound({ on: snd[1] === "ON", vol: Number(snd[2]) });
            } else if (sn) {
                probes.current = probes.current.filter((p) => p !== "serial");
                setSerial(sn[1] === "none" ? null : sn[1]);
            } else if (probes.current.length > 0 && !reply.ok && /unknown command/i.test(reply.text)) {
                // firmware plus ancien : pas d'erreur à l'écran
                if (probes.current.shift() === "sound") setSound(null);
                else setSerial(null);
                return;
            }
            if (reply.fromConsole || !reply.ok) log(`< ${reply.text}`);
            if (!reply.ok) toast(reply.text.replace(/^ERR\s*/, ""), "error");
        });
        return () => {
            client.setMediaListener(null);
            client.setSyncListener(null);
            client.setLightListener(null);
            client.setBatteryListener(null);
            client.setReplyListener(null);
        };
    }, [client]);

    useEffect(() => saveJson(PEQ15_KEY, peqBands), [peqBands]);

    // Démo : piste fictive pour visualiser l'interface sans enceinte
    useEffect(() => {
        if (demo) {
            setMedia({
                ...EMPTY_MEDIA,
                connected: true,
                status: MediaPlayStatus.Playing,
                title: "Nuit blanche",
                artist: "Démo Volti",
                album: "Session",
                durationMs: 215000,
                positionMs: 42000,
                receivedAt: Date.now(),
            });
        } else if (!connected) {
            setMedia(EMPTY_MEDIA);
        }
    }, [demo, connected]);

    const interactive = connected || demo;
    const updates = useUpdates(client, connected, demo, toast, log);

    const exec = (cmd: string) => {
        if (connected) client.sendCommand(cmd);
        else if (demo) log(`[démo] > ${cmd}`);
    };

    const throttled = (key: string, cmd: string) => {
        if (connected) client.sendThrottled(key, cmd, 45);
    };

    const setParam = (key: NumericParamKey, val: number) => {
        setState((prev) => ({ ...prev, p: { ...prev.p, [key]: val } }));
        throttled(key, key === "master_vol" ? `vol ${val}` : `set ${key} ${val}`);
    };

    const setFlag = (key: FlagKey, on: boolean) => {
        const v = on ? 1 : 0;
        setState((prev) => ({ ...prev, p: { ...prev.p, [key]: v } }));
        exec(key === "bypass" || key === "comfort" ? `${key} ${v}` : `set ${key} ${v}`);
    };

    const setSource = (idx: number, mode: string) => {
        setState((prev) => ({ ...prev, src: idx }));
        exec(`source ${mode}`);
    };

    // Volume utilisateur = volume AVRCP du téléphone ; repli sur master_vol (ancien firmware)
    const avrcVolume = media.volumePct !== null;
    const volume = demo && !connected ? demoVolume : avrcVolume ? (media.volumePct as number) : state.p.master_vol;
    const setVolume = (val: number) => {
        const v = Math.max(0, Math.min(100, Math.round(val)));
        if (demo && !connected) {
            setDemoVolume(v);
            return;
        }
        if (!avrcVolume) {
            setParam("master_vol", v);
            return;
        }
        setMedia((prev) => ({ ...prev, volumePct: v }));
        throttled("avol", `avol ${v}`);
    };

    const mediaCommand = (cmd: MediaCommand) => {
        if (connected) {
            client.mediaCommand(cmd);
            return;
        }
        if (!demo) return;
        log(`[démo] > media ${cmd}`);
        if (cmd === "toggle" || cmd === "play" || cmd === "pause") {
            setMedia((prev) => {
                const playing = prev.status === MediaPlayStatus.Playing;
                const nextPlaying = cmd === "toggle" ? !playing : cmd === "play";
                return {
                    ...prev,
                    status: nextPlaying ? MediaPlayStatus.Playing : MediaPlayStatus.Paused,
                    positionMs: playing ? prev.positionMs + (Date.now() - prev.receivedAt) : prev.positionMs,
                    receivedAt: Date.now(),
                };
            });
        } else if (cmd === "next" || cmd === "prev") {
            setMedia((prev) => ({ ...prev, positionMs: 0, receivedAt: Date.now() }));
        }
    };

    // --- Profils & graves -------------------------------------------------

    /** Preset Dynamic Bass correspondant aux paramètres courants, null = personnalisé. */
    const bassMode: string | null = useMemo(() => {
        for (const preset of DYNAMIC_BASS_PRESETS) {
            const keys = Object.keys(preset.values) as DynamicBassParamKey[];
            if (keys.every((k) => Math.abs(state.p[k] - preset.values[k]) < 0.06)) return preset.id;
        }
        return null;
    }, [state.p]);

    const applyBassPreset = (presetId: string) => {
        const preset = DYNAMIC_BASS_PRESETS.find((p) => p.id === presetId);
        if (!preset) return;
        for (const [k, v] of Object.entries(preset.values) as [DynamicBassParamKey, number][]) {
            if (Math.abs(state.p[k] - v) > 1e-4) exec(`set ${k} ${v}`);
        }
        setState((prev) => ({ ...prev, p: { ...prev.p, ...preset.values } }));
    };

    // Profil actif déduit des paramètres réels : reste juste après reconnexion,
    // et se désélectionne seul dès qu'un réglage du son est modifié.
    const activeProfile: string | null = useMemo(() => {
        const same = (vals: Record<string, number>) =>
            Object.entries(vals).every(([k, x]) => k === "master_vol" || k === "bypass" || Math.abs((state.p as unknown as Record<string, number>)[k] - x) < 0.06);
        for (const f of FACTORY_PROFILES) {
            const vals = factoryProfileParams(f.id);
            if (vals && same(vals)) return `factory:${f.id}`;
        }
        for (const u of profiles) {
            const vals = Object.fromEntries(Object.entries(u.params).filter(([k]) => SOUND_KEYS.has(k) || k === "comfort"));
            if (same(vals)) return `user:${u.name}`;
        }
        return null;
    }, [state.p, profiles]);

    const applyFactoryProfile = (id: string) => {
        const vals = factoryProfileParams(id);
        if (!vals) return;
        // Affichage immédiat (comme les profils perso) ; le firmware applique la même table
        setState((prev) => ({ ...prev, p: { ...prev.p, ...vals } }));
        exec(`preset ${id}`);
        if (connected) window.setTimeout(() => client.refreshState().catch(() => {}), 300);
    };

    const saveProfile = (name: string) => {
        const clean = name.trim().slice(0, 32);
        if (!clean) return;
        const snap: UserProfile = {
            name: clean,
            createdAt: new Date().toLocaleDateString(),
            params: { ...state.p },
        };
        const next = [snap, ...profiles.filter((p) => p.name !== clean)];
        setProfiles(next);
        saveJson(PROFILES_KEY, next);
        toast(`Profil « ${clean} » enregistré`);
    };

    const applyProfile = (prof: UserProfile) => {
        for (const [k, v] of Object.entries(prof.params)) {
            if (k === "master_vol") continue;
            if (k === "bypass" || WIRING_KEYS.has(k)) continue;
            if (k === "comfort") exec(`comfort ${v >= 0.5 ? 1 : 0}`);
            else if (k === "mic_hpf") exec(`set mic_hpf ${v >= 0.5 ? 1 : 0}`);
            else exec(`set ${k} ${v}`);
        }
        const wiring = { xover: state.p.xover, xo_freq: state.p.xo_freq, xo_delay: state.p.xo_delay };
        setState((prev) => ({ ...prev, p: { ...prev.p, ...prof.params, ...wiring, master_vol: prev.p.master_vol, bypass: prev.p.bypass } }));
    };

    const deleteProfile = (name: string) => {
        const next = profiles.filter((p) => p.name !== name);
        setProfiles(next);
        saveJson(PROFILES_KEY, next);
    };

    // Comparer : bypass momentané tant que le bouton est maintenu
    const compareStart = () => {
        if (!interactive || comparing || state.p.bypass >= 0.5) return;
        setComparing(true);
        exec("bypass 1");
    };
    const compareEnd = () => {
        if (!comparing) return;
        setComparing(false);
        exec("bypass 0");
    };

    // --- Égaliseurs -------------------------------------------------------

    const setEqMode = (m: EqMode) => {
        setEqModeState(m);
        exec(`eqmode ${m === "peq15" ? 1 : 0}`);
    };

    const resetEq3 = () => {
        setState((prev) => ({ ...prev, p: { ...prev.p, eq_bass: 0, eq_mid: 0, eq_treble: 0 } }));
        exec("set eq_bass 0");
        exec("set eq_mid 0");
        exec("set eq_treble 0");
    };

    const changeBand = (bank: PeqBank, idx: number, patch: Partial<PeqBand>) => {
        const setter = bank === "eq" ? setPeqBands : setCalBands;
        setter((prev) => {
            const next = prev.map((b, i) => (i === idx ? { ...b, ...patch } : b));
            const b = next[idx];
            if (b) {
                if (connected) client.sendThrottled(`${bank}_b${idx}`, formatPeqCmd(bank, b), 45);
                else if (demo) log(`[démo] > ${formatPeqCmd(bank, b)}`);
            }
            return next;
        });
    };

    const resetBank = (bank: PeqBank) => {
        (bank === "eq" ? setPeqBands : setCalBands)(freshBands());
        exec(`peq_reset ${bank}`);
    };

    const setCalEnabled = (on: boolean) => {
        setCalEnabledState(on);
        exec(`cal ${on ? 1 : 0}`);
    };

    /** Remplace toute la banque de calibration et l'active (import REW, mesure au micro). */
    const applyCalBands = (bands: PeqBand[]) => {
        setCalBands(bands);
        setCalEnabledState(true);
        exec("peq_reset cal");
        for (const b of bands) {
            if (b.enabled || Math.abs(b.gain) > 0.01) exec(formatPeqCmd("cal", b));
        }
        exec("cal 1");
    };

    // --- Sons système ------------------------------------------------------

    const setSoundOn = (on: boolean) => {
        setSound((s) => (s ? { ...s, on } : s));
        exec(`sound ${on ? "on" : "off"}`);
    };
    const setSoundVol = (vol: number) => {
        setSound((s) => (s ? { ...s, vol } : s));
        if (connected) client.sendThrottled("sound_vol", `sound vol ${vol}`, 150);
    };
    const playSound = (id: (typeof SYSTEM_SOUNDS)[number][0]) => exec(`sound ${id}`);

    const importRew = async (file: File) => {
        const res = parseRewFilters(await file.text());
        if (res.importedCount === 0) {
            toast(`Aucun filtre REW valide dans « ${file.name} »`, "error");
            return;
        }
        applyCalBands(res.bands);
        toast(`${res.importedCount} filtre(s) REW importé(s)` + (res.skippedCount ? `, ${res.skippedCount} ignoré(s)` : ""));
    };

    // --- Lumières : bandeau LED & DMX512 ---------------------------------

    useEffect(() => {
        if (led.mode !== "off") lastLedMode.current = led.mode;
    }, [led.mode]);

    const setLed = (patch: Partial<LedState>) => {
        setLedState((prev) => ({ ...prev, ...patch }));
        if (patch.mode !== undefined) exec(`led mode ${patch.mode}`);
        if (patch.bri !== undefined) throttled("led_bri", `led bri ${patch.bri}`);
        if (patch.color !== undefined) throttled("led_color", `led color ${patch.color}`);
        if (patch.speed !== undefined) throttled("led_speed", `led speed ${patch.speed}`);
        if (patch.sens !== undefined) throttled("led_sens", `led sens ${patch.sens}`);
        if (patch.count !== undefined) throttled("led_count", `led count ${patch.count}`);
        if (patch.status !== undefined) exec(`led status ${patch.status ? 1 : 0}`);
    };

    const setLedOn = (on: boolean) => {
        setLedState((prev) => ({ ...prev, mode: on ? lastLedMode.current : "off" }));
        exec(on ? "led on" : "led off");
    };

    const setDmx = (patch: Partial<DmxState>) => {
        const next = { ...dmx, ...patch };
        setDmxState(next);
        if (patch.enabled !== undefined) exec(`dmx ${patch.enabled ? "on" : "off"}`);
        if (patch.sync !== undefined) exec(`dmx sync ${patch.sync ? 1 : 0}`);
        if (patch.blackout !== undefined) exec(`dmx bo ${patch.blackout ? 1 : 0}`);
        if (patch.astrobe !== undefined) exec(`dmx astrobe ${patch.astrobe ? 1 : 0}`);
        if (patch.bri !== undefined) throttled("dmx_bri", `dmx bri ${patch.bri}`);
        if (patch.strobe !== undefined) throttled("dmx_strobe", `dmx strobe ${patch.strobe}`);
        if (patch.color !== undefined) throttled("dmx_color", `dmx color ${patch.color}`);
        if (patch.mhMode !== undefined || patch.mhSpeed !== undefined || patch.mhRange !== undefined)
            throttled("dmx_mh", `dmx mh ${DMX_MH_MODES[next.mhMode]?.id ?? "sweep"} ${next.mhSpeed} ${next.mhRange}`);
        if (patch.pan !== undefined || patch.tilt !== undefined) throttled("dmx_pt", `dmx pt ${next.pan} ${next.tilt}`);
    };

    const setFixture = (slot: number, f: DmxFixture) => {
        setDmxState((prev) => ({ ...prev, fixtures: prev.fixtures.map((x, i) => (i === slot ? { ...f } : x)) }));
        exec(formatFixCmd(slot, f));
    };

    /** Flash plein feu tant que le bouton est maintenu. */
    const dmxFlash = (on: boolean) => {
        setDmxState((prev) => ({ ...prev, flash: on }));
        exec(on ? "dmx flash on" : "dmx flash off");
    };

    const dmxChannel = (ch: number, val: number | null) =>
        val === null ? exec("dmx ch clear") : throttled(`dmx_ch${ch}`, `dmx ch ${ch} ${val}`);

    const resetLights = (kind: "led" | "dmx") => {
        if (kind === "led") setLedState((prev) => ({ ...DEFAULT_LED, max: prev.max }));
        else setDmxState(DEFAULT_DMX);
        exec(`${kind} reset`);
        if (connected) window.setTimeout(() => client.refreshLights(kind).catch(() => {}), 300);
    };

    // Démo : éclairage disponible ; hors connexion : inconnu
    const ledAvailable = demo && !connected ? true : lightSupport.led === true;
    const dmxAvailable = demo && !connected ? true : lightSupport.dmx === true;

    // --- Batterie ----------------------------------------------------------

    const batteryLow = battery?.hw === true && battery.low;
    useEffect(() => {
        if (batteryLow) toast(battery?.pct != null ? `Batterie faible : ${battery.pct} %` : "Batterie faible", "error");
    }, [batteryLow]);

    const refreshBattery = () => {
        if (connected) client.refreshBattery().catch(() => {});
    };

    /** Affichage immédiat, puis relecture : le firmware recalcule la charge à la mesure suivante (200 ms). */
    const patchBattery = (next: (b: BatteryState) => BatteryState) => {
        setBatteryState((prev) => {
            if (!prev) return prev;
            const b = next(prev);
            if (connected || b.chem === "off") return connected ? b : { ...b, pct: null, rawPct: null };
            // Démo : tension replacée dans la plage choisie
            return { ...b, rawPct: 72, pct: Math.round(72 / b.step) * b.step, mv: Math.round(b.vmin + 0.63 * (b.vmax - b.vmin)) };
        });
        if (!connected) return;
        window.clearTimeout(batteryTimer.current);
        batteryTimer.current = window.setTimeout(() => client.refreshBattery().catch(() => {}), 700);
    };

    const setBattery = (patch: Partial<Pick<BatteryState, "step" | "led" | "ledStyle" | "cutoff" | "rtop">>) => {
        patchBattery((b) => ({ ...b, ...patch }));
        if (patch.step !== undefined) exec(`bat step ${patch.step}`);
        if (patch.led !== undefined) exec(`bat led ${patch.led ? 1 : 0}`);
        if (patch.ledStyle !== undefined) exec(`bat led ${patch.ledStyle}`);
        if (patch.cutoff !== undefined) exec(`bat cutoff ${patch.cutoff ? 1 : 0}`);
        if (patch.rtop !== undefined) exec(`bat rtop ${patch.rtop}`);
    };

    const setBatteryPack = (chem: BatteryChemId, cells: number) => {
        if (!battery) return;
        const next = withPack(battery, chem, cells);
        patchBattery((b) => withPack(b, chem, cells));
        if (chem !== battery.chem) exec(`bat mode ${chem}`);
        else throttled("bat_cells", `bat cells ${next.cells}`);
    };

    const setBatteryRange = (vmin: number, vmax: number) => {
        patchBattery((b) => ({ ...b, chem: "custom", vmin: Math.round(vmin * 1000), vmax: Math.round(vmax * 1000) }));
        exec(`bat range ${vmin.toFixed(2)} ${vmax.toFixed(2)}`);
    };

    /** Tension lue au multimètre, null = efface l'étalonnage. */
    const calibrateBattery = (volts: number | null) => {
        patchBattery((b) => b);
        exec(volts === null ? "bat cal reset" : `bat cal ${volts.toFixed(2)}`);
    };

    const showBattery = () => exec("bat show");

    const resetBattery = () => {
        patchBattery((b) => ({ ...DEFAULT_BATTERY, mv: b.mv, pinMv: b.pinMv, vin: b.vin, hw: b.hw }));
        exec("bat reset");
    };

    // --- Codec & système --------------------------------------------------

    const setCodecLevel = (key: "pga" | "vol", v: number) => {
        setState((prev) => ({ ...prev, c: { ...prev.c, [key]: v } }));
        throttled(`codec_${key}`, `codec_${key} ${v}`);
    };

    const setCodecFlag = (key: "m" | "mb", on: boolean) => {
        setState((prev) => ({ ...prev, c: { ...prev.c, [key]: on ? 1 : 0 } }));
        exec(`${key === "m" ? "codec_mute" : "codec_micbias"} ${on ? 1 : 0}`);
    };

    const setPots = (on: boolean) => {
        setState((prev) => ({ ...prev, pots: on ? 1 : 0 }));
        exec(`pots ${on ? 1 : 0}`);
    };

    const rename = (name: string) => {
        const clean = name.replace(/["\\]/g, "").trim().slice(0, 24);
        if (!clean) {
            toast("Nom invalide (1 à 24 caractères)", "error");
            return;
        }
        setState((prev) => ({ ...prev, name: clean }));
        exec(`name ${clean}`);
        toast("Nom enregistré. Il apparaîtra au prochain redémarrage Bluetooth.");
    };

    const factoryReset = () => {
        exec("reset");
        if (connected) window.setTimeout(() => client.refreshState().catch(() => {}), 300);
        toast("Réglages d'usine restaurés");
    };

    const consoleSend = (cmd: string) => {
        if (connected) client.sendConsoleCommand(cmd);
        else if (demo) log(`[démo] > ${cmd}`);
    };

    const setExpert = (on: boolean) => {
        setExpertState(on);
        saveJson(EXPERT_KEY, on);
    };

    const startDemo = () => {
        setDemo(true);
        setSound({ on: true, vol: 50 });
        setBatteryState({ ...DEFAULT_BATTERY, hw: true, vin: true, mv: 48830, pinMv: 2183, pct: 70, rawPct: 72 });
        // Démo : un petit kit de projecteurs pour visualiser la page Lumières
        setDmxState((prev) =>
            prev.fixtures.some((f) => f.addr > 0)
                ? prev
                : {
                      ...prev,
                      enabled: true,
                      fixtures: prev.fixtures.map((f, i) =>
                          i === 0 ? { addr: 1, prof: 5, role: 1, bri: 100, en: true }
                          : i === 1 ? { addr: 6, prof: 5, role: 3, bri: 90, en: true }
                          : i === 2 ? { addr: 11, prof: 9, role: 0, bri: 100, en: true }
                          : f
                      ),
                  }
        );
    };
    const leave = () => {
        if (connected) client.disconnect();
        setDemo(false);
        setSound(undefined);
        setSerial(undefined);
        setBatteryState(null);
        setLightSupport({ led: null, dmx: null });
    };

    return {
        client,
        state,
        connected,
        demo,
        interactive,
        /** Effets d'écoute disponibles (firmware récent, ou hors ligne / démo). */
        fx: !connected || state.x !== undefined,
        /** Filtre actif 2 voies : xover, xo_freq, xo_delay suivent les 4 effets dans le tableau « x ». */
        crossover: !connected || (state.x?.length ?? 0) >= FX_KEYS.length,
        media,
        sync,
        toasts,
        logs,
        expert,
        eqMode,
        peqBands,
        calEnabled,
        calBands,
        profiles,
        activeProfile,
        comparing,
        bassMode,
        led,
        dmx,
        ledAvailable,
        dmxAvailable,
        lightsChecked: lightSupport.led !== null || (demo && !connected),
        updates,
        setLed,
        setLedOn,
        setDmx,
        setFixture,
        dmxFlash,
        dmxChannel,
        resetLights,
        volume,
        avrcVolume,
        exec,
        setParam,
        setFlag,
        setSource,
        setVolume,
        mediaCommand,
        applyBassPreset,
        applyFactoryProfile,
        saveProfile,
        applyProfile,
        deleteProfile,
        compareStart,
        compareEnd,
        setEqMode,
        resetEq3,
        changeBand,
        resetBank,
        setCalEnabled,
        importRew,
        applyCalBands,
        sound,
        serial,
        setSoundOn,
        setSoundVol,
        playSound,
        /** Indicateurs en direct : `false` si l'enceinte n'a pas CHAR_METER (ou hors ligne). */
        watchMeter: (cb: MeterListener | null) => (connected ? client.watchMeter(cb) : Promise.resolve(false)),
        /** null si l'enceinte ne mesure pas sa batterie (ancien firmware ou carte sans pont diviseur). */
        battery: battery?.hw ? battery : null,
        refreshBattery,
        setBattery,
        setBatteryPack,
        setBatteryRange,
        calibrateBattery,
        showBattery,
        resetBattery,
        setCodecLevel,
        setCodecFlag,
        setPots,
        rename,
        factoryReset,
        consoleSend,
        setExpert,
        startDemo,
        leave,
        toast,
    };
}

export type Volti = ReturnType<typeof useVolti>;
