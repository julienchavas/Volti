import { useEffect, useMemo, useRef, useState } from "preact/hooks";
import { VoltiBleClient } from "./ble/voltiBle";
import { ConnectScreen } from "./components/ConnectScreen";
import { FreqChart } from "./components/FreqChart";
import { MediaPlayer } from "./components/MediaPlayer";
import { ParametricEq15 } from "./components/ParametricEq15";
import { ParamSlider } from "./components/ParamSlider";
import { parseRewFilters } from "./dsp/rewParser";
import {
    ACTIVE_SOURCE_LABELS,
    CODEC_IN_VALUES,
    CODEC_OUT_VALUES,
    COMFORT_PARAMS,
    DEFAULT_PEQ15_BANDS,
    DEFAULT_STATE,
    DSP_GROUPS,
    DYNAMIC_BASS_PRESETS,
    DynamicBassParamKey,
    DynamicBassPreset,
    EQ_PARAMS,
    EqMode,
    MIX_PARAMS,
    NumericParamKey,
    PeqBand,
    PRESET_LIST,
    SRC_LABELS,
    SRC_MODES,
    VoltiState,
    EMPTY_MEDIA,
    MediaCommand,
    MediaPlayStatus,
    MediaTrackInfo,
    SyncState,
} from "./types/volti";

type TabId = "sound" | "mix" | "dsp";

interface SavedProfile {
    name: string;
    createdAt: string;
    params: Record<string, number>;
}

const LOCAL_PROFILES_KEY = "volti_custom_profiles_v1";
const EQ_MODE_KEY = "volti_eq_mode_v1";
const PEQ15_KEY = "volti_peq15_v1";

function loadLocalProfiles(): SavedProfile[] {
    try {
        const raw = localStorage.getItem(LOCAL_PROFILES_KEY);
        return raw ? (JSON.parse(raw) as SavedProfile[]) : [];
    } catch {
        return [];
    }
}

function loadEqMode(): EqMode {
    try {
        return localStorage.getItem(EQ_MODE_KEY) === "peq15" ? "peq15" : "simple";
    } catch {
        return "simple";
    }
}

function loadPeq15(): PeqBand[] {
    try {
        const raw = localStorage.getItem(PEQ15_KEY);
        if (!raw) return DEFAULT_PEQ15_BANDS.map((b) => ({ ...b }));
        const parsed = JSON.parse(raw) as PeqBand[];
        if (Array.isArray(parsed) && parsed.length === 15) return parsed;
    } catch {
        /* fallback */
    }
    return DEFAULT_PEQ15_BANDS.map((b) => ({ ...b }));
}

export function App() {
    const [state, setState] = useState<VoltiState>(DEFAULT_STATE);
    const [connected, setConnected] = useState(false);
    const [demoMode, setDemoMode] = useState(false);
    const [media, setMedia] = useState<MediaTrackInfo>(EMPTY_MEDIA);
    const [syncState, setSyncState] = useState<SyncState>("unsupported");
    const [toasts, setToasts] = useState<{ id: number; text: string }[]>([]);
    const toastSeq = useRef(0);
    const [demoVolume, setDemoVolume] = useState(60);
    const [suppressAutoConnect, setSuppressAutoConnect] = useState(false);
    const [activeTab, setActiveTab] = useState<TabId>("sound");
    const [eqMode, setEqMode] = useState<EqMode>(loadEqMode);
    const [peqBands, setPeqBands] = useState<PeqBand[]>(loadPeq15);
    const [selectedBandIdx, setSelectedBandIdx] = useState(8);
    const [calEnabled, setCalEnabled] = useState(false);
    const [calBands, setCalBands] = useState<PeqBand[]>(() => DEFAULT_PEQ15_BANDS.map((b) => ({ ...b })));
    const [selectedCalBandIdx, setSelectedCalBandIdx] = useState(0);
    const rewFileRef = useRef<HTMLInputElement>(null);
    const [activeGlobalPreset, setActiveGlobalPreset] = useState<string | null>(null);
    const [btNameInput, setBtNameInput] = useState("Volti");
    const [cliInput, setCliInput] = useState("");
    const [cliHistory, setCliHistory] = useState<string[]>([]);
    const [historyIdx, setHistoryIdx] = useState(-1);
    const [logs, setLogs] = useState<string[]>([
        'Prêt. Touchez "Connecter" ou lancez le mode Démo.',
    ]);
    const [profiles, setProfiles] = useState<SavedProfile[]>(loadLocalProfiles);
    const [newProfileName, setNewProfileName] = useState("");
    const logEndRef = useRef<HTMLPreElement>(null);

    const appendLog = (msg: string) => {
        const ts = new Date().toLocaleTimeString();
        setLogs((prev) => [...prev.slice(-120), `[${ts}] ${msg}`]);
    };

    const client = useMemo(() => {
        let ref: VoltiBleClient;
        ref = new VoltiBleClient(
            (incoming) => {
                setState((prev) => {
                    const next: VoltiState = {
                        ...prev,
                        ...incoming,
                        c: incoming.c ? { ...prev.c, ...incoming.c } : prev.c,
                        p: incoming.p ? { ...prev.p, ...incoming.p } : prev.p,
                    };
                    if (typeof incoming.name === "string" && incoming.name.length > 0) {
                        setBtNameInput(incoming.name);
                    }
                    return next;
                });
            },
            (isConn, devName) => {
                setConnected(isConn);
                if (isConn) {
                    setDemoMode(false);
                    if (devName) setBtNameInput(devName);
                    void ref.readPeqState().then((peq) => {
                        if (!peq) return;
                        setCalEnabled(peq.calEnabled);
                        setEqMode(peq.eqMode);
                        setCalBands(peq.calBands);
                        setPeqBands(peq.userBands);
                    });
                }
            },
            appendLog
        );
        return ref;
    }, []);

    const showToast = (text: string) => {
        const id = ++toastSeq.current;
        setToasts((prev) => [...prev.slice(-2), { id, text }]);
        window.setTimeout(() => setToasts((prev) => prev.filter((t) => t.id !== id)), 4500);
    };

    useEffect(() => {
        client.setMediaListener(setMedia);
        client.setSyncListener(setSyncState);
        client.setReplyListener((reply) => {
            if (reply.fromConsole) {
                appendLog(`< ${reply.text}`);
            } else if (!reply.ok) {
                appendLog(`< ${reply.text}`);
            }
            if (!reply.ok) showToast(reply.text.replace(/^ERR\s*/, ""));
        });
        return () => {
            client.setMediaListener(null);
            client.setSyncListener(null);
            client.setReplyListener(null);
        };
    }, [client]);

    // Mode démo : piste fictive pour visualiser le lecteur sans enceinte
    useEffect(() => {
        if (demoMode) {
            setMedia({
                ...EMPTY_MEDIA,
                connected: true,
                status: MediaPlayStatus.Playing,
                title: "Titre de démonstration",
                artist: "Volti",
                album: "Démo",
                durationMs: 215000,
                positionMs: 42000,
                receivedAt: Date.now(),
            });
        } else if (!connected) {
            setMedia(EMPTY_MEDIA);
        }
    }, [demoMode, connected]);

    const handleMediaCommand = (cmd: MediaCommand) => {
        if (connected) {
            client.mediaCommand(cmd);
        } else if (demoMode) {
            appendLog(`[Démo] > media ${cmd}`);
            if (cmd === "play" || cmd === "pause") {
                setMedia((prev) => ({
                    ...prev,
                    status: cmd === "play" ? MediaPlayStatus.Playing : MediaPlayStatus.Paused,
                    positionMs:
                        prev.status === MediaPlayStatus.Playing
                            ? prev.positionMs + (Date.now() - prev.receivedAt)
                            : prev.positionMs,
                    receivedAt: Date.now(),
                }));
            }
        }
    };

    useEffect(() => {
        try {
            localStorage.setItem(EQ_MODE_KEY, eqMode);
        } catch {
            /* ignore */
        }
    }, [eqMode]);

    useEffect(() => {
        try {
            localStorage.setItem(PEQ15_KEY, JSON.stringify(peqBands));
        } catch {
            /* ignore */
        }
    }, [peqBands]);

    useEffect(() => {
        if (logEndRef.current) {
            logEndRef.current.scrollTop = logEndRef.current.scrollHeight;
        }
    }, [logs]);

    useEffect(() => {
        if (state.codec === "pcm_tx" && activeTab === "mix") {
            setActiveTab("sound");
        }
    }, [state.codec, activeTab]);

    const interactive = connected || demoMode;
    const isPcmTx = state.codec === "pcm_tx";
    const isEs8388 = state.codec === "es8388";
    const bypassOn = state.p.bypass >= 0.5;
    const comfortOn = state.p.comfort >= 0.5;
    const micHpfOn = state.p.mic_hpf >= 0.5;
    const potsOn = state.pots === 1;
    const codecMuteOn = state.c.m === 1;
    const codecMicBiasOn = state.c.mb === 1;

    // Détecte automatiquement si les paramètres courants correspondent à un preset Dynamic Bass
    const activeDynamicBassId = useMemo(() => {
        for (const preset of DYNAMIC_BASS_PRESETS) {
            const matches = (Object.keys(preset.values) as DynamicBassParamKey[]).every(
                (k) => Math.abs(state.p[k] - preset.values[k]) < 0.06
            );
            if (matches) return preset.id;
        }
        return null;
    }, [state.p]);

    const execCmd = (cmd: string) => {
        if (connected) {
            client.sendCommand(cmd);
        } else if (demoMode) {
            appendLog(`[Démo] > ${cmd}`);
        }
    };

    const setDspParam = (key: NumericParamKey, val: number) => {
        setState((prev) => ({ ...prev, p: { ...prev.p, [key]: val } }));
        if (connected) {
            const cmd = key === "master_vol" ? `vol ${val}` : `set ${key} ${val}`;
            client.sendThrottled(key, cmd, 45);
        }
    };

    const applyDynamicBassPreset = (preset: DynamicBassPreset) => {
        const entries = Object.entries(preset.values) as [DynamicBassParamKey, number][];
        for (const [k, v] of entries) {
            if (Math.abs(state.p[k] - v) > 1e-4) {
                execCmd(`set ${k} ${v}`);
            }
        }
        setState((prev) => ({
            ...prev,
            p: { ...prev.p, ...preset.values },
        }));
        appendLog(`Dynamic Bass : "${preset.label}" appliqué.`);
    };

    // Volume utilisateur = volume AVRCP du téléphone (synchronisé dans les deux sens).
    // Firmware sans volume AVRCP (ancien) : repli sur le plafond DSP master_vol.
    const avrcVolumeAvailable = media.volumePct !== null;
    const userVolume = demoMode
        ? demoVolume
        : avrcVolumeAvailable
          ? (media.volumePct as number)
          : state.p.master_vol;

    const setUserVolume = (val: number) => {
        const v = Math.max(0, Math.min(100, Math.round(val)));
        if (demoMode && !connected) {
            setDemoVolume(v);
            return;
        }
        if (!avrcVolumeAvailable) {
            setDspParam("master_vol", v);
            return;
        }
        setMedia((prev) => ({ ...prev, volumePct: v }));
        if (connected) client.sendThrottled("avol", `avol ${v}`, 45);
    };

    const stepVolume = (delta: number) => {
        if (!interactive) return;
        setUserVolume(userVolume + delta);
    };

    const saveLocalProfile = () => {
        const clean = newProfileName.trim();
        if (!clean) return;
        const snap: SavedProfile = {
            name: clean,
            createdAt: new Date().toLocaleDateString(),
            params: { ...state.p },
        };
        const updated = [snap, ...profiles.filter((p) => p.name !== clean)];
        setProfiles(updated);
        localStorage.setItem(LOCAL_PROFILES_KEY, JSON.stringify(updated));
        setNewProfileName("");
        appendLog(`Profil personnel "${clean}" sauvegardé.`);
    };

    const applyLocalProfile = (prof: SavedProfile) => {
        for (const [k, v] of Object.entries(prof.params)) {
            if (k === "master_vol") continue;
            if (k === "bypass") execCmd(`bypass ${v >= 0.5 ? 1 : 0}`);
            else if (k === "comfort") execCmd(`comfort ${v >= 0.5 ? 1 : 0}`);
            else execCmd(`set ${k} ${v}`);
        }
        setState((prev) => ({ ...prev, p: { ...prev.p, ...prof.params } }));
        appendLog(`Profil personnel "${prof.name}" appliqué.`);
    };

    const deleteLocalProfile = (name: string) => {
        const updated = profiles.filter((p) => p.name !== name);
        setProfiles(updated);
        localStorage.setItem(LOCAL_PROFILES_KEY, JSON.stringify(updated));
    };

    const handleDisconnectClick = () => {
        setSuppressAutoConnect(true);
        if (connected) {
            client.disconnect();
        } else {
            setDemoMode(false);
        }
    };

    const formatPeqCmd = (bank: "cal" | "eq", b: PeqBand) =>
        `peq ${bank} ${b.id} ${b.type} ${b.freq.toFixed(1)} ${b.gain.toFixed(2)} ${b.q.toFixed(2)} ${b.enabled ? 1 : 0}`;

    const handleBandChange = (idx: number, patch: Partial<PeqBand>) => {
        setPeqBands((prev) => {
            const next = prev.map((b, i) => (i === idx ? { ...b, ...patch } : b));
            const updated = next[idx];
            if (updated) {
                if (connected) client.sendThrottled(`eq_b${idx}`, formatPeqCmd("eq", updated), 45);
                else if (demoMode) appendLog(`[Démo] > ${formatPeqCmd("eq", updated)}`);
            }
            return next;
        });
    };

    const resetPeq15 = () => {
        setPeqBands(DEFAULT_PEQ15_BANDS.map((b) => ({ ...b })));
        execCmd("peq_reset eq");
        appendLog("Égaliseur 15 bandes remis à 0 dB.");
    };

    const handleCalBandChange = (idx: number, patch: Partial<PeqBand>) => {
        setCalBands((prev) => {
            const next = prev.map((b, i) => (i === idx ? { ...b, ...patch } : b));
            const updated = next[idx];
            if (updated) {
                if (connected) client.sendThrottled(`cal_b${idx}`, formatPeqCmd("cal", updated), 45);
                else if (demoMode) appendLog(`[Démo] > ${formatPeqCmd("cal", updated)}`);
            }
            return next;
        });
    };

    const resetCalPeq = () => {
        setCalBands(DEFAULT_PEQ15_BANDS.map((b) => ({ ...b })));
        execCmd("peq_reset cal");
        appendLog("Calibration REW remise à 0 dB.");
    };

    const handleRewFileImport = async (e: Event) => {
        const input = e.target as HTMLInputElement;
        const file = input.files?.[0];
        if (!file) return;
        const text = await file.text();
        input.value = "";
        const res = parseRewFilters(text);
        if (res.importedCount === 0) {
            appendLog(`Aucun filtre REW valide trouvé dans "${file.name}".`);
            return;
        }
        setCalBands(res.bands);
        setCalEnabled(true);
        setSelectedCalBandIdx(0);
        execCmd("peq_reset cal");
        for (const b of res.bands) {
            if (b.enabled || Math.abs(b.gain) > 0.01) {
                execCmd(formatPeqCmd("cal", b));
            }
        }
        execCmd("cal 1");
        appendLog(
            `REW importé (${file.name}) : ${res.importedCount} filtre(s) chargé(s)` +
                (res.skippedCount > 0 ? `, ${res.skippedCount} ignoré(s)` : "") +
                "."
        );
    };

    const handleRenameBt = () => {
        const clean = btNameInput.replace(/["\\]/g, "").trim().slice(0, 24);
        if (!clean) {
            appendLog("Nom Bluetooth invalide (1 à 24 caractères).");
            return;
        }
        setBtNameInput(clean);
        execCmd(`name ${clean}`);
    };

    const handleCliSubmit = () => {
        const trimmed = cliInput.trim();
        if (!trimmed) return;
        if (connected) {
            client.sendConsoleCommand(trimmed);
        } else if (demoMode) {
            appendLog(`[Démo] > ${trimmed}`);
        }
        setCliHistory((prev) => [trimmed, ...prev.slice(0, 39)]);
        setHistoryIdx(-1);
        setCliInput("");
    };

    return (
        <div class="app-viewport">
            <div class="ambient-glow" />

            {toasts.length > 0 && (
                <div class="toast-stack" role="status" aria-live="polite">
                    {toasts.map((t) => (
                        <div key={t.id} class="toast error">
                            {t.text}
                        </div>
                    ))}
                </div>
            )}

            {!interactive ? (
                <ConnectScreen
                    client={client}
                    suppressAutoConnect={suppressAutoConnect}
                    onConnectedTransition={() => {
                        setSuppressAutoConnect(false);
                        setActiveTab("sound");
                    }}
                    onDemo={() => {
                        setSuppressAutoConnect(true);
                        setDemoMode(true);
                        setActiveTab("sound");
                    }}
                />
            ) : (
                <>
                    <div class="app-shell screen-enter">
                        {/* TOP HEADER SONY / BOSE */}
                        <header class="topbar">
                            <div class="brand-ident">
                                <span class="brand-kicker">VOLTI ACOUSTICS</span>
                                <div class="brand-title-row">
                                    <h1>{state.name}</h1>
                                    <span class={`status-pill ${connected ? "online" : demoMode ? "demo" : ""}`}>
                                        <i class="status-dot" />
                                        {connected ? "Connecté" : "Démo"}
                                    </span>
                                    {connected && syncState !== "unsupported" && (
                                        <span
                                            class={`sync-pill ${syncState}`}
                                            title="Réglages appliqués par l'enceinte et sauvegardés automatiquement (5 s)"
                                        >
                                            {syncState === "synced"
                                                ? "✓ Synchronisé"
                                                : syncState === "pending"
                                                  ? "Envoi…"
                                                  : "Non confirmé"}
                                        </span>
                                    )}
                                </div>
                            </div>

                            <div class="top-actions">
                                <button
                                    class={`connect-btn ${connected ? "disconnect" : ""}`}
                                    onClick={handleDisconnectClick}
                                >
                                    {connected ? "Changer" : "Quitter Démo"}
                                </button>
                            </div>
                        </header>

                        {/* HERO SPEAKER CARD */}
                <section class="hero-card">
                    <div class="hero-top">
                        <div class={`speaker-visual ${interactive && state.act > 0 ? "playing" : ""}`}>
                            <img src="./logo.png" alt="Volti" class="volti-logo-img" />
                            <span class="wave-ring r1" />
                            <span class="wave-ring r2" />
                        </div>

                        <div class="hero-meta">
                            <div class="meta-chips">
                                <span class={`meta-chip ${state.act > 0 && interactive ? "active" : ""}`}>
                                    {interactive ? (ACTIVE_SOURCE_LABELS[state.act] ?? "Veille") : "Enceinte en attente"}
                                </span>
                                <span class="meta-chip">{state.codec.toUpperCase()}</span>
                                {bypassOn && <span class="meta-chip danger">DSP BYPASS</span>}
                            </div>
                        </div>
                    </div>

                    {/* Sélecteur de source segmenté (pleine largeur) */}
                    <div class="hero-source">
                        <div class="segmented-control" role="group" aria-label="Source audio">
                                {SRC_MODES.map((mode, idx) => {
                                    const disabled =
                                        !interactive || (isPcmTx && (mode === "aux" || mode === "mix"));
                                    return (
                                        <button
                                            key={mode}
                                            class={`seg-btn ${state.src === idx ? "selected" : ""}`}
                                            disabled={disabled}
                                            onClick={() => {
                                                setState((prev) => ({ ...prev, src: idx }));
                                                execCmd(`source ${mode}`);
                                            }}
                                        >
                                            {mode === "bt" ? (
                                                <>
                                                    <span class="lbl-full">{SRC_LABELS[mode]}</span>
                                                    <span class="lbl-short">BT</span>
                                                </>
                                            ) : (
                                                SRC_LABELS[mode]
                                            )}
                                        </button>
                                    );
                                })}
                        </div>
                    </div>

                    {/* Barre Volume Général */}
                    <div class="hero-volume">
                        <button
                            class="step-btn"
                            disabled={!interactive}
                            onClick={() => stepVolume(-5)}
                            aria-label="Baisser le volume"
                        >
                            −
                        </button>
                        <div class="hero-vol-slider">
                            <ParamSlider
                                label="Volume"
                                min={0}
                                max={100}
                                step={1}
                                value={userVolume}
                                unit="%"
                                accent="gold"
                                disabled={!interactive}
                                onChange={setUserVolume}
                            />
                        </div>
                        <button
                            class="step-btn"
                            disabled={!interactive}
                            onClick={() => stepVolume(5)}
                            aria-label="Augmenter le volume"
                        >
                            +
                        </button>
                    </div>

                    <MediaPlayer media={media} disabled={!interactive} onCommand={handleMediaCommand} />
                </section>

                {/* ONGLET 1 : SON & EQ */}
                {activeTab === "sound" && (
                    <main key="sound" class="stack tab-enter">
                        {/* ANALYSEUR & EQ 3 / 15 BANDES */}
                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow">ACOUSTIQUE</span>
                                    <h2>Courbe & Égaliseur</h2>
                                </div>
                                <div class="row-actions">
                                    <button
                                        class={`pill-toggle ${bypassOn ? "danger-on" : ""}`}
                                        disabled={!interactive}
                                        onClick={() => {
                                            const next = bypassOn ? 0 : 1;
                                            setState((prev) => ({ ...prev, p: { ...prev.p, bypass: next } }));
                                            execCmd(`bypass ${next}`);
                                        }}
                                    >
                                        Bypass : {bypassOn ? "ON" : "OFF"}
                                    </button>
                                    <button
                                        class="ghost-btn small"
                                        disabled={!interactive}
                                        onClick={() => {
                                            if (eqMode === "peq15") {
                                                resetPeq15();
                                            } else {
                                                setState((prev) => ({
                                                    ...prev,
                                                    p: { ...prev.p, eq_bass: 0, eq_mid: 0, eq_treble: 0 },
                                                }));
                                                execCmd("set eq_bass 0");
                                                execCmd("set eq_mid 0");
                                                execCmd("set eq_treble 0");
                                            }
                                        }}
                                    >
                                        EQ 0 dB
                                    </button>
                                </div>
                            </div>

                            <div class="eq-mode-switch" role="group" aria-label="Mode d'égaliseur">
                                <button
                                    type="button"
                                    class={`seg-btn ${eqMode === "simple" ? "selected" : ""}`}
                                    onClick={() => {
                                        setEqMode("simple");
                                        execCmd("eqmode 0");
                                    }}
                                >
                                    3 bandes
                                </button>
                                <button
                                    type="button"
                                    class={`seg-btn ${eqMode === "peq15" ? "selected" : ""}`}
                                    onClick={() => {
                                        setEqMode("peq15");
                                        execCmd("eqmode 1");
                                    }}
                                >
                                    15 bandes (Avancé)
                                </button>
                            </div>

                            <FreqChart
                                params={state.p}
                                eqMode={eqMode}
                                peqBands={peqBands}
                                selectedBandIdx={selectedBandIdx}
                                onSelectBand={setSelectedBandIdx}
                            />

                            {eqMode === "simple" ? (
                                <div class="sliders-block">
                                    {EQ_PARAMS.map((p) => (
                                        <ParamSlider
                                            {...p}
                                            key={p.key}
                                            defaultValue={p.def}
                                            value={state.p[p.key]}
                                            accent="gold"
                                            disabled={!interactive}
                                            onChange={(v) => setDspParam(p.key, v)}
                                        />
                                    ))}
                                </div>
                            ) : (
                                <ParametricEq15
                                    bands={peqBands}
                                    selectedIdx={selectedBandIdx}
                                    disabled={!interactive}
                                    onSelectBand={setSelectedBandIdx}
                                    onChangeBand={handleBandChange}
                                    onResetAll={resetPeq15}
                                />
                            )}
                        </section>

                        {/* ANTI-AGRESSION AUDITIVE AVEC INTERRUPTEUR INTÉGRÉ */}
                        <section class={`card comfort-card ${comfortOn ? "comfort-active" : ""}`}>
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow emerald-text">PROTECTION FATIGUE</span>
                                    <h2>Anti-Agression Auditive</h2>
                                </div>

                                <label class="switch-wrap">
                                    <span class="switch-label">{comfortOn ? "Actif" : "Inactif"}</span>
                                    <input
                                        type="checkbox"
                                        checked={comfortOn}
                                        disabled={!interactive}
                                        onChange={(e) => {
                                            const next = (e.target as HTMLInputElement).checked ? 1 : 0;
                                            setState((prev) => ({ ...prev, p: { ...prev.p, comfort: next } }));
                                            execCmd(`comfort ${next}`);
                                        }}
                                    />
                                    <span class="switch-slider" />
                                </label>
                            </div>

                            <p class="card-desc">
                                Creuse la zone de sensibilité de l’oreille humaine (2,5 – 5 kHz). La courbe affiche{" "}
                                {comfortOn
                                    ? "l’atténuation active en vert."
                                    : "un aperçu pointillé vert avant activation."}
                            </p>

                            <div class="sliders-block">
                                {COMFORT_PARAMS.map((p) => (
                                    <ParamSlider
                                        {...p}
                                        key={p.key}
                                        defaultValue={p.def}
                                        value={state.p[p.key]}
                                        accent="emerald"
                                        disabled={!interactive}
                                        onChange={(v) => setDspParam(p.key, v)}
                                    />
                                ))}
                            </div>
                        </section>

                        {/* PRESETS DYNAMIC BASS */}
                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow ice-text">PSYCHO-ACOUSTIQUE & AGC</span>
                                    <h2>Presets Dynamic Bass</h2>
                                </div>
                                <span class="badge-subtle">
                                    {activeDynamicBassId
                                        ? DYNAMIC_BASS_PRESETS.find((b) => b.id === activeDynamicBassId)?.label
                                        : "Personnalisé"}
                                </span>
                            </div>

                            <div class="preset-grid">
                                {DYNAMIC_BASS_PRESETS.map((bp) => {
                                    const isSelected = activeDynamicBassId === bp.id;
                                    return (
                                        <button
                                            key={bp.id}
                                            class={`preset-tile bass-tile ${isSelected ? "selected" : ""}`}
                                            disabled={!interactive}
                                            onClick={() => applyDynamicBassPreset(bp)}
                                        >
                                            <div class="tile-top">
                                                <span class="tile-title">{bp.label}</span>
                                                <span class="tile-tag">{bp.tag}</span>
                                            </div>
                                            <span class="tile-desc">{bp.desc}</span>
                                        </button>
                                    );
                                })}
                            </div>
                        </section>

                        {/* PRESETS GLOBAUX FIRMWARE */}
                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow">SIGNATURES</span>
                                    <h2>Modes Sonores Volti</h2>
                                </div>
                            </div>

                            <div class="preset-grid">
                                {PRESET_LIST.map((pr) => (
                                    <button
                                        key={pr.id}
                                        class={`preset-tile ${activeGlobalPreset === pr.id ? "selected" : ""}`}
                                        disabled={!interactive}
                                        onClick={() => {
                                            setActiveGlobalPreset(pr.id);
                                            execCmd(`preset ${pr.id}`);
                                        }}
                                    >
                                        <div class="tile-top">
                                            <span class="tile-title">{pr.label}</span>
                                        </div>
                                        <span class="tile-desc">{pr.desc}</span>
                                    </button>
                                ))}
                            </div>
                        </section>

                        {/* PROFILS PERSONNELS NAVIGATEUR */}
                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow">MÉMOIRE LOCALE</span>
                                    <h2>Mes Profils</h2>
                                </div>
                            </div>
                            <div class="inline-form">
                                <input
                                    type="text"
                                    placeholder="Nom du profil (ex: Salon Soirée)"
                                    value={newProfileName}
                                    onInput={(e) => setNewProfileName((e.target as HTMLInputElement).value)}
                                />
                                <button
                                    class="connect-btn"
                                    onClick={saveLocalProfile}
                                    disabled={!newProfileName.trim()}
                                >
                                    Enregistrer
                                </button>
                            </div>
                            {profiles.length > 0 && (
                                <div class="profile-list">
                                    {profiles.map((prof) => (
                                        <div key={prof.name} class="profile-item">
                                            <div>
                                                <strong>{prof.name}</strong>
                                                <small>{prof.createdAt}</small>
                                            </div>
                                            <div class="row-actions">
                                                <button
                                                    class="ghost-btn small"
                                                    disabled={!interactive}
                                                    onClick={() => applyLocalProfile(prof)}
                                                >
                                                    Appliquer
                                                </button>
                                                <button
                                                    class="pill-toggle danger-on"
                                                    onClick={() => deleteLocalProfile(prof.name)}
                                                >
                                                    Suppr.
                                                </button>
                                            </div>
                                        </div>
                                    ))}
                                </div>
                            )}
                        </section>
                    </main>
                )}

                {/* ONGLET 2 : MIX & KARAOKE */}
                {activeTab === "mix" && !isPcmTx && (
                    <main key="mix" class="stack tab-enter">
                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow">ENTRÉES ANALOGIQUES</span>
                                    <h2>Mixage & Karaoké</h2>
                                </div>
                                <button
                                    class={`pill-toggle ${micHpfOn ? "gold-on" : ""}`}
                                    disabled={!interactive}
                                    onClick={() => {
                                        const next = micHpfOn ? 0 : 1;
                                        setState((prev) => ({ ...prev, p: { ...prev.p, mic_hpf: next } }));
                                        execCmd(`set mic_hpf ${next}`);
                                    }}
                                >
                                    HPF Voix 100 Hz : {micHpfOn ? "ON" : "OFF"}
                                </button>
                            </div>
                            <div class="sliders-block">
                                {MIX_PARAMS.map((p) => (
                                    <ParamSlider
                                        {...p}
                                        key={p.key}
                                        defaultValue={p.def}
                                        value={state.p[p.key]}
                                        accent="gold"
                                        disabled={!interactive}
                                        onChange={(v) => setDspParam(p.key, v)}
                                    />
                                ))}
                            </div>
                        </section>

                        {isEs8388 && (
                            <section class="card">
                                <div class="card-head">
                                    <div>
                                        <span class="section-eyebrow">CODEC ES8388</span>
                                        <h2>Préampli & Entrée Micro</h2>
                                    </div>
                                    <button
                                        class={`pill-toggle ${codecMicBiasOn ? "gold-on" : ""}`}
                                        disabled={!interactive}
                                        onClick={() => {
                                            const next = codecMicBiasOn ? 0 : 1;
                                            setState((prev) => ({ ...prev, c: { ...prev.c, mb: next } }));
                                            execCmd(`codec_micbias ${next}`);
                                        }}
                                    >
                                        MICBIAS : {codecMicBiasOn ? "ON" : "OFF"}
                                    </button>
                                </div>

                                <div class="param">
                                    <div class="param-head">
                                        <span class="param-label">Sélection d’entrée</span>
                                        <span class="param-code">codec_in</span>
                                    </div>
                                    <select
                                        value={CODEC_IN_VALUES[state.c.in] ?? "lin1"}
                                        disabled={!interactive}
                                        onChange={(e) => execCmd(`codec_in ${(e.target as HTMLSelectElement).value}`)}
                                    >
                                        <option value="lin1">LIN1 / RIN1 (Ligne 1)</option>
                                        <option value="lin2">LIN2 / RIN2 (Ligne 2 / AUX)</option>
                                        <option value="diff1">DIFF1 (Différentielle 1)</option>
                                        <option value="diff2">DIFF2 (Différentielle 2)</option>
                                    </select>
                                </div>

                                <ParamSlider
                                    label="Gain PGA entrée"
                                    code="codec_pga"
                                    min={0}
                                    max={24}
                                    step={3}
                                    value={state.c.pga}
                                    defaultValue={0}
                                    unit="dB"
                                    accent="gold"
                                    disabled={!interactive}
                                    onChange={(v) => {
                                        setState((prev) => ({ ...prev, c: { ...prev.c, pga: v } }));
                                        if (connected) client.sendThrottled("codec_pga", `codec_pga ${v}`, 45);
                                    }}
                                />
                            </section>
                        )}
                    </main>
                )}

                {/* ONGLET 3 : LABO DSP & MATÉRIEL */}
                {activeTab === "dsp" && (
                    <main key="dsp" class="stack tab-enter">
                        {/* CALIBRATION ACOUSTIQUE REW (15 BANDES) */}
                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow ice-text">CORRECTION PIÈCE / ENCEINTE</span>
                                    <h2>Calibration Acoustique (REW)</h2>
                                </div>
                                <div class="row-actions">
                                    <button
                                        type="button"
                                        class={`pill-toggle ${calEnabled ? "emerald-on" : ""}`}
                                        disabled={!interactive}
                                        onClick={() => {
                                            const next = !calEnabled;
                                            setCalEnabled(next);
                                            execCmd(`cal ${next ? 1 : 0}`);
                                        }}
                                    >
                                        Calibration : {calEnabled ? "ON" : "OFF"}
                                    </button>
                                    <button
                                        type="button"
                                        class="connect-btn"
                                        style={{ padding: "7px 14px", fontSize: "0.8rem" }}
                                        disabled={!interactive}
                                        onClick={() => rewFileRef.current?.click()}
                                    >
                                        Importer REW (.txt)
                                    </button>
                                    <input
                                        ref={rewFileRef}
                                        type="file"
                                        accept=".txt,.cfg,text/plain"
                                        style={{ display: "none" }}
                                        onChange={handleRewFileImport}
                                    />
                                </div>
                            </div>
                            <p class="card-desc">
                                Charge un fichier d'égalisation exporté depuis REW (EQ → Export filter settings as text) pour
                                linéariser l'enceinte indépendamment de l'EQ utilisateur.
                            </p>

                            <FreqChart
                                params={state.p}
                                calibrationOnly
                                calEnabled={calEnabled}
                                peqBands={calBands}
                                selectedBandIdx={selectedCalBandIdx}
                                onSelectBand={setSelectedCalBandIdx}
                            />

                            <ParametricEq15
                                bands={calBands}
                                selectedIdx={selectedCalBandIdx}
                                disabled={!interactive}
                                gainMax={18}
                                note="Appliquée après l'EQ utilisateur. Pensez à cliquer sur Sauver NVS pour conserver la calibration après redémarrage."
                                onSelectBand={setSelectedCalBandIdx}
                                onChangeBand={handleCalBandChange}
                                onResetAll={resetCalPeq}
                            />
                        </section>

                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow">SYSTÈME & FLASH</span>
                                    <h2>Mémoire NVS & Périphérique</h2>
                                </div>
                                <button
                                    class={`pill-toggle ${potsOn ? "emerald-on" : ""}`}
                                    disabled={!interactive}
                                    onClick={() => {
                                        const next = potsOn ? 0 : 1;
                                        setState((prev) => ({ ...prev, pots: next }));
                                        execCmd(`pots ${next}`);
                                    }}
                                >
                                    Potards : {potsOn ? "ON" : "OFF"}
                                </button>
                            </div>
                            <p class="card-desc">
                                Tous les réglages sont sauvegardés automatiquement en flash 5 s après la dernière modification. Activation des potentiomètres physiques et renommage Bluetooth.
                            </p>

                            <div class="action-grid">
                                <button
                                    class="ghost-btn"
                                    disabled={!interactive}
                                    onClick={() => {
                                        execCmd("load");
                                        if (connected) {
                                            window.setTimeout(() => client.refreshState().catch(() => { }), 80);
                                        }
                                    }}
                                >
                                    Recharger NVS
                                </button>
                                <button class="ghost-btn" disabled={!interactive} onClick={() => execCmd("reset")}>
                                    Défauts usine
                                </button>
                            </div>

                            <div class="inline-form" style={{ marginTop: "14px" }}>
                                <input
                                    type="text"
                                    maxLength={24}
                                    value={btNameInput}
                                    disabled={!interactive}
                                    onInput={(e) => setBtNameInput((e.target as HTMLInputElement).value)}
                                    placeholder="Nom Bluetooth"
                                />
                                <button class="connect-btn" disabled={!interactive} onClick={handleRenameBt}>
                                    Renommer
                                </button>
                            </div>
                        </section>

                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow">EXPERT</span>
                                    <h2>Limites de niveau</h2>
                                </div>
                            </div>
                            <p class="card-desc">
                                Plafonds de sortie réglés une fois pour toutes (enceinte, HP, ampli). L'utilisateur ne règle
                                que le volume du téléphone ; le volume codec ES8388 se trouve dans « Configuration ES8388 ».
                            </p>
                            <ParamSlider
                                label="Plafond de sortie DSP"
                                code="master_vol"
                                min={0}
                                max={100}
                                step={1}
                                value={state.p.master_vol}
                                defaultValue={80}
                                unit="%"
                                accent="ice"
                                disabled={!interactive}
                                onChange={(v) => setDspParam("master_vol", v)}
                            />
                        </section>

                        {DSP_GROUPS.map((g) => (
                            <section key={g.title} class="card">
                                <div class="card-head">
                                    <div>
                                        <span class="section-eyebrow">FAUST DSP</span>
                                        <h2>{g.title}</h2>
                                    </div>
                                </div>
                                <div class="sliders-block">
                                    {g.params.map((p) => (
                                        <ParamSlider
                                            {...p}
                                            key={p.key}
                                            code={p.key}
                                            defaultValue={p.def}
                                            value={state.p[p.key]}
                                            accent="ice"
                                            disabled={!interactive}
                                            onChange={(v) => setDspParam(p.key, v)}
                                        />
                                    ))}
                                </div>
                            </section>
                        ))}

                        {isEs8388 && (
                            <section class="card">
                                <div class="card-head">
                                    <div>
                                        <span class="section-eyebrow">SORTIES ANALOGIQUES</span>
                                        <h2>Configuration ES8388</h2>
                                    </div>
                                    <button
                                        class={`pill-toggle ${codecMuteOn ? "danger-on" : ""}`}
                                        disabled={!interactive}
                                        onClick={() => {
                                            const next = codecMuteOn ? 0 : 1;
                                            setState((prev) => ({ ...prev, c: { ...prev.c, m: next } }));
                                            execCmd(`codec_mute ${next}`);
                                        }}
                                    >
                                        Mute DAC : {codecMuteOn ? "ON" : "OFF"}
                                    </button>
                                </div>

                                <div class="param">
                                    <div class="param-head">
                                        <span class="param-label">Sortie DAC</span>
                                        <span class="param-code">codec_out</span>
                                    </div>
                                    <p class="param-hint">Sélectionne les broches analogiques actives sur le codec ES8388 (OUT1 sur Volti).</p>
                                    <select
                                        value={CODEC_OUT_VALUES[state.c.out] ?? "both"}
                                        disabled={!interactive}
                                        onChange={(e) => execCmd(`codec_out ${(e.target as HTMLSelectElement).value}`)}
                                    >
                                        <option value="both">OUT1 + OUT2 (Les deux)</option>
                                        <option value="out1">OUT1 uniquement (Casque / L1)</option>
                                        <option value="out2">OUT2 uniquement (Ampli / L2)</option>
                                    </select>
                                </div>

                                <ParamSlider
                                    label="Volume matériel ES8388"
                                    code="codec_vol"
                                    hint="Gain analogique de l'étage de sortie du codec (91 % ≈ 0 dB pleine échelle, 100 % = +4,5 dB)."
                                    min={0}
                                    max={100}
                                    step={1}
                                    value={state.c.vol}
                                    defaultValue={85}
                                    unit="%"
                                    accent="gold"
                                    disabled={!interactive}
                                    onChange={(v) => {
                                        setState((prev) => ({ ...prev, c: { ...prev.c, vol: v } }));
                                        if (connected) client.sendThrottled("codec_vol", `codec_vol ${v}`, 45);
                                    }}
                                />
                            </section>
                        )}

                        <section class="card">
                            <div class="card-head">
                                <div>
                                    <span class="section-eyebrow">DIAGNOSTIC</span>
                                    <h2>Console BLE GATT</h2>
                                </div>
                            </div>
                            <p class="card-desc">
                                Envoie des commandes texte directes à l'ESP32 (ex. list, tone 440 2000, regs, heap).
                            </p>
                            <div class="inline-form">
                                <input
                                    type="text"
                                    placeholder="ex: avol 40, set bass_gain 8, media"
                                    value={cliInput}
                                    disabled={!interactive}
                                    onInput={(e) => setCliInput((e.target as HTMLInputElement).value)}
                                    onKeyDown={(e) => {
                                        if (e.key === "Enter") handleCliSubmit();
                                        else if (e.key === "ArrowUp" && cliHistory.length > 0) {
                                            e.preventDefault();
                                            const next = Math.min(cliHistory.length - 1, historyIdx + 1);
                                            setHistoryIdx(next);
                                            setCliInput(cliHistory[next]);
                                        } else if (e.key === "ArrowDown") {
                                            e.preventDefault();
                                            const next = Math.max(-1, historyIdx - 1);
                                            setHistoryIdx(next);
                                            setCliInput(next >= 0 ? cliHistory[next] : "");
                                        }
                                    }}
                                />
                                <button class="connect-btn" disabled={!interactive} onClick={handleCliSubmit}>
                                    Envoyer
                                </button>
                            </div>
                            <pre ref={logEndRef} class="log-box">
                                {logs.join("\n")}
                            </pre>
                        </section>
                    </main>
                )}
            </div>

            {/* BARRE DE NAVIGATION BASSE TYPE SONY / BOSE */}
            <nav class="bottom-nav" role="tablist" aria-label="Navigation principale">
                <button
                    role="tab"
                    aria-selected={activeTab === "sound"}
                    class={`nav-item ${activeTab === "sound" ? "active" : ""}`}
                    onClick={() => setActiveTab("sound")}
                >
                    <svg viewBox="0 0 24 24" class="nav-icon">
                        <path d="M4 15v-6m4 9V6m4 11V7m4 8V9m4 5v-4" stroke="currentColor" strokeWidth="2" strokeLinecap="round" />
                    </svg>
                    <span>Son & EQ</span>
                </button>

                {!isPcmTx && (
                    <button
                        role="tab"
                        aria-selected={activeTab === "mix"}
                        class={`nav-item ${activeTab === "mix" ? "active" : ""}`}
                        onClick={() => setActiveTab("mix")}
                    >
                        <svg viewBox="0 0 24 24" class="nav-icon">
                            <path d="M12 3a3 3 0 0 0-3 3v6a3 3 0 0 0 6 0V6a3 3 0 0 0-3-3Zm-7 9a7 7 0 0 0 14 0M12 19v3" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" />
                        </svg>
                        <span>Mix & Voix</span>
                    </button>
                )}

                <button
                    role="tab"
                    aria-selected={activeTab === "dsp"}
                    class={`nav-item ${activeTab === "dsp" ? "active" : ""}`}
                    onClick={() => setActiveTab("dsp")}
                >
                    <svg viewBox="0 0 24 24" class="nav-icon">
                        <path d="M4 7h10m4 0h2M4 17h4m4 0h8M14 5v4M8 15v4" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" />
                    </svg>
                    <span>Labo DSP</span>
                </button>
            </nav>
                </>
            )}
        </div>
    );
}