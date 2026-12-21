import { useEffect, useRef, useState } from "preact/hooks";
import { CurveChart } from "../components/CurveChart";
import { Peq15Editor } from "../components/Peq15Editor";
import { SYSTEM_SOUNDS, type Volti } from "../state/useVolti";
import { LED_MODES } from "../lights/lights";
import { CODEC_OUT_VALUES, DSP_GROUPS } from "../types/volti";
import { Icon, IconName } from "../ui/icons";
import { FixturesPage, LightsPage } from "./LightsPage";
import { UpdatePage, hasUpdate, updateSub } from "./UpdatePage";
import { AutoCalPage } from "./AutoCalPage";
import { MetersPage } from "./MetersPage";
import { BatteryPage, batterySub } from "./BatteryPage";
import { PageHeader, Panel, Row, Section, Slider, SoonRow, Switch, ToggleRow } from "../ui/kit";
import type { FutureId } from "../sound/catalog";
import { APP_BUILD } from "../update/updates";

export type SettingsPage = "home" | "name" | "lights" | "fixtures" | "update" | "soon" | "limits" | "cal" | "autocal" | "meters" | "sounds" | "battery" | "output" | "dsp" | "codec" | "console";

const SYNC_LABEL = { synced: "Synchronisé", pending: "Envoi…", stale: "Non confirmé", unsupported: "—" } as const;

/** Onglet Réglages : enceinte, fonctions à venir, mode Expert (sous-pages). */
export function SettingsScreen({
    v,
    page,
    setPage,
    onBack,
}: {
    v: Volti;
    page: SettingsPage;
    setPage: (p: SettingsPage) => void;
    /** Retour personnalisé (ex. page Moteur ouverte depuis l'onglet Son). */
    onBack?: () => void;
}) {
    const back = onBack ?? (() => setPage("home"));

    useEffect(() => window.scrollTo({ top: 0 }), [page]);

    if (page === "name") return <NamePage v={v} onBack={back} />;
    if (page === "lights") return <LightsPage v={v} onBack={back} onFixtures={() => setPage("fixtures")} />;
    if (page === "fixtures") return <FixturesPage v={v} onBack={() => setPage("lights")} />;
    if (page === "update") return <UpdatePage v={v} onBack={back} />;
    if (page === "soon") return <SoonPage onBack={back} />;
    if (page === "limits") return <LimitsPage v={v} onBack={back} />;
    if (page === "cal") return <CalPage v={v} onBack={back} onMeasure={() => setPage("autocal")} />;
    if (page === "autocal") return <AutoCalPage v={v} onBack={() => setPage(v.expert ? "cal" : "home")} />;
    if (page === "meters") return <MetersPage v={v} onBack={back} />;
    if (page === "sounds") return <SoundsPage v={v} onBack={back} />;
    if (page === "battery") return <BatteryPage v={v} onBack={back} />;
    if (page === "output") return <OutputPage v={v} onBack={back} />;
    if (page === "dsp") return <DspPage v={v} onBack={back} />;
    if (page === "codec") return <CodecPage v={v} onBack={back} />;
    if (page === "console") return <ConsolePage v={v} onBack={back} />;

    const { state, interactive } = v;
    return (
        <main class="screen">
            <header class="screen-title">
                <h1>Réglages</h1>
            </header>

            <Section title="Enceinte">
                <Panel class="list">
                    <Row icon="speaker" title="Nom" value={state.name} chevron onClick={() => setPage("name")} />
                    <ToggleRow
                        icon="sound"
                        title="Boutons physiques"
                        sub="Potentiomètres de tonalité sur l'enceinte"
                        checked={state.pots === 1}
                        disabled={!interactive}
                        onChange={v.setPots}
                    />
                    {v.battery && (
                        <Row icon="battery" title="Batterie" sub={batterySub(v.battery)} chevron onClick={() => setPage("battery")} />
                    )}
                    <Row icon="light" title="Lumières" sub={lightsSub(v)} chevron onClick={() => setPage("lights")} />
                    <Row
                        icon="bell"
                        title="Sons de l'enceinte"
                        sub={v.sound ? (v.sound.on ? `Activés · ${v.sound.vol} %` : "Désactivés") : "Démarrage, connexion, appairage"}
                        chevron
                        onClick={() => setPage("sounds")}
                    />
                    <Row
                        icon="ruler"
                        title="Calibration de la pièce"
                        sub={v.calEnabled && v.calBands.some((b) => b.enabled) ? "Active" : "Mesure avec le micro du téléphone"}
                        chevron
                        onClick={() => setPage(v.expert ? "cal" : "autocal")}
                    />
                    <Row icon="meter" title="Indicateurs en direct" sub="Niveau, limiteur et spectre" chevron onClick={() => setPage("meters")} />
                </Panel>
            </Section>

            <Section title="Système">
                <Panel class="list">
                    <Row
                        icon="upload"
                        title="Mise à jour"
                        sub={updateSub(v)}
                        value={hasUpdate(v) ? <span class="update-dot" aria-label="Mise à jour disponible" /> : undefined}
                        chevron
                        onClick={() => setPage("update")}
                    />
                    <Row
                        icon="clock"
                        title="Fonctions à venir"
                        sub="En préparation"
                        chevron
                        onClick={() => setPage("soon")}
                    />
                </Panel>
            </Section>

            <Section title="Mode Expert">
                <Panel class="list">
                    <ToggleRow
                        icon="sliders"
                        title="Afficher les réglages avancés"
                        sub="Égaliseur 15 bandes, calibration détaillée, DSP, codec, console"
                        checked={v.expert}
                        accent="ice"
                        onChange={v.setExpert}
                    />
                    {v.expert && (
                        <>
                            <Row icon="level" title="Limites de niveau" sub="Plafonds DSP et codec" chevron onClick={() => setPage("limits")} />
                            {v.crossover && (
                                <Row
                                    icon="crossover"
                                    title="Filtre actif 2 voies"
                                    sub={state.p.xover >= 0.5 ? `Coupure à ${state.p.xo_freq} Hz` : "Désactivé"}
                                    chevron
                                    onClick={() => setPage("output")}
                                />
                            )}
                            <Row icon="wave" title="Moteur de graves" sub="Psycho-acoustique & AGC" chevron onClick={() => setPage("dsp")} />
                            {state.codec === "es8388" && (
                                <Row icon="chip" title="Codec ES8388" sub="Sorties, volume matériel" chevron onClick={() => setPage("codec")} />
                            )}
                            <Row icon="terminal" title="Console" sub="Commandes texte" chevron onClick={() => setPage("console")} />
                        </>
                    )}
                </Panel>
            </Section>

            <Section title="À propos">
                <Panel class="list">
                    <Row icon="info" title="Connexion" value={v.connected ? "Bluetooth LE" : v.demo ? "Démo" : "—"} />
                    <Row icon="check" title="Réglages" value={SYNC_LABEL[v.sync]} sub="Sauvegarde automatique dans l'enceinte" />
                    <Row icon="chip" title="Codec" value={state.codec.toUpperCase()} />
                    <Row
                        icon="reset"
                        title="Réglages d'usine"
                        sub="Remet tous les réglages sonores par défaut"
                        tone="danger"
                        disabled={!interactive}
                        onClick={() => {
                            if (window.confirm("Restaurer les réglages d'usine ? Cette action est définitive.")) v.factoryReset();
                        }}
                    />
                    <Row icon="leave" title={v.connected ? "Changer d'enceinte" : "Quitter la démo"} onClick={v.leave} />
                </Panel>
                <p class="version">Volti · application {v.updates.appVersion}{APP_BUILD ? ` (${APP_BUILD})` : ""}{v.updates.device ? ` · enceinte ${v.updates.device.fw}` : ""}{v.serial ? ` · n° ${v.serial}` : ""}</p>
            </Section>
        </main>
    );
}

/** Fonctions annoncées : quand l'une arrive, retirer sa ligne ici et ajouter le vrai réglage à sa place. */
const SOON: { title: string; items: [FutureId, IconName][] }[] = [
    {
        title: "Son",
        items: [["speakerProfiles", "speaker"], ["share", "share"], ["sourceProfiles", "bluetooth"]],
    },
    { title: "Karaoké", items: [["voiceRemoval", "voice"], ["ducking", "level"], ["antiFeedback", "ear"]] },
    { title: "Enceinte", items: [["standby", "power"], ["wizard", "wand"], ["multi", "speakers"], ["security", "lock"]] },
];

function SoonPage({ onBack }: { onBack: () => void }) {
    return (
        <main class="screen">
            <PageHeader title="Fonctions à venir" onBack={onBack} sub="Elles arriveront avec les prochaines mises à jour" />
            {SOON.map((g) => (
                <Section key={g.title} title={g.title}>
                    <Panel class="list">
                        {g.items.map(([id, icon]) => (
                            <SoonRow key={id} id={id} icon={icon} />
                        ))}
                    </Panel>
                </Section>
            ))}
        </main>
    );
}

// Curseur de coupure en échelle logarithmique (40 Hz – 4 kHz), arrondi à des valeurs lisibles
const XO_MIN = 40;
const XO_MAX = 4000;
const xoPos = (f: number) => Math.round((1000 * Math.log(f / XO_MIN)) / Math.log(XO_MAX / XO_MIN));
const xoFreq = (pos: number) => {
    const f = XO_MIN * Math.pow(XO_MAX / XO_MIN, pos / 1000);
    return f < 100 ? Math.round(f) : f < 1000 ? Math.round(f / 5) * 5 : Math.round(f / 50) * 50;
};

function OutputPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const { state, interactive } = v;
    return (
        <main class="screen">
            <PageHeader title="Filtre actif 2 voies" onBack={onBack} sub="Linkwitz-Riley 24 dB/octave" />
            <p class="note">
                Sortie gauche : aigus. Sortie droite : graves. Le son passe en mono. N'activez le filtre que si chaque
                sortie alimente son propre ampli (tweeter et woofer, ou enceinte et caisson), et réglez la coupure avant.
            </p>
            <Panel class="list">
                <ToggleRow
                    icon="crossover"
                    title="Activer le filtre"
                    sub="Reste actif en comparaison et après une remise à zéro"
                    checked={state.p.xover >= 0.5}
                    disabled={!interactive}
                    onChange={(on) => v.setFlag("xover", on)}
                />
            </Panel>
            <Panel class="pad">
                <Slider
                    label="Fréquence de coupure"
                    code="xo_freq"
                    min={0}
                    max={1000}
                    step={1}
                    def={xoPos(2000)}
                    unit="Hz"
                    value={xoPos(state.p.xo_freq)}
                    format={() => String(state.p.xo_freq)}
                    disabled={!interactive}
                    onChange={(pos) => v.setParam("xo_freq", xoFreq(pos))}
                />
                <Slider
                    label="Alignement"
                    code="xo_delay"
                    hint="Positif : retarde les aigus. Négatif : retarde les graves."
                    min={-10}
                    max={10}
                    step={0.1}
                    def={0}
                    detent={0}
                    unit="ms"
                    value={state.p.xo_delay}
                    disabled={!interactive}
                    onChange={(x) => v.setParam("xo_delay", x)}
                />
            </Panel>
        </main>
    );
}

function NamePage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const [name, setName] = useState(v.state.name);
    return (
        <main class="screen">
            <PageHeader title="Nom de l'enceinte" onBack={onBack} sub="Visible par vos appareils Bluetooth" />
            <Panel class="pad">
                <input
                    class="big-input"
                    maxLength={24}
                    value={name}
                    disabled={!v.interactive}
                    onInput={(e) => setName((e.target as HTMLInputElement).value)}
                />
                <button
                    class="primary-btn"
                    disabled={!v.interactive || !name.trim() || name.trim() === v.state.name}
                    onClick={() => {
                        v.rename(name);
                        onBack();
                    }}
                >
                    Enregistrer
                </button>
            </Panel>
        </main>
    );
}

/** Résumé de l'éclairage affiché sur la ligne « Lumières ». */
function lightsSub(v: Volti): string {
    if (v.lightsChecked && !v.ledAvailable && !v.dmxAvailable) return "Non disponible sur ce firmware";
    const parts: string[] = [];
    if (v.ledAvailable) parts.push(v.led.mode === "off" ? "Bandeau éteint" : `Bandeau : ${LED_MODES.find((m) => m.id === v.led.mode)?.label ?? ""}`);
    if (v.dmxAvailable && v.dmx.enabled) parts.push("DMX actif");
    return parts.join(" · ") || "Bandeau LED et projecteurs DMX";
}

function LimitsPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const { state, interactive } = v;
    return (
        <main class="screen">
            <PageHeader title="Limites de niveau" onBack={onBack} sub="Réglées une fois pour l'enceinte, le HP et l'ampli" />
            <p class="note">
                L'utilisateur ne règle que le volume du téléphone. Ces plafonds limitent la sortie à chaque étage pour
                éviter la saturation.
            </p>
            <Panel class="pad">
                <Slider
                    label="Plafond DSP"
                    code="master_vol"
                    min={0}
                    max={100}
                    step={1}
                    def={80}
                    unit="%"
                    accent="ice"
                    value={state.p.master_vol}
                    disabled={!interactive}
                    onChange={(x) => v.setParam("master_vol", x)}
                />
                <Slider
                    label="Marge avant limiteur"
                    code="out_gain"
                    min={-24}
                    max={6}
                    step={0.5}
                    def={-1.5}
                    detent={0}
                    unit="dB"
                    accent="ice"
                    value={state.p.out_gain}
                    disabled={!interactive}
                    onChange={(x) => v.setParam("out_gain", x)}
                />
                {state.codec === "es8388" && (
                    <Slider
                        label="Plafond codec"
                        code="codec_vol"
                        hint="91 % ≈ 0 dB pleine échelle, 100 % = +4,5 dB"
                        min={0}
                        max={100}
                        step={1}
                        def={85}
                        unit="%"
                        accent="ice"
                        value={state.c.vol}
                        disabled={!interactive}
                        onChange={(x) => v.setCodecLevel("vol", x)}
                    />
                )}
            </Panel>
        </main>
    );
}

function CalPage({ v, onBack, onMeasure }: { v: Volti; onBack: () => void; onMeasure: () => void }) {
    const [sel, setSel] = useState(0);
    const fileRef = useRef<HTMLInputElement>(null);
    const { interactive } = v;
    return (
        <main class="screen">
            <PageHeader title="Calibration" onBack={onBack} sub="Correction de l'enceinte et de la pièce" />
            <Panel class="list">
                <ToggleRow
                    icon="ruler"
                    title="Appliquer la calibration"
                    sub="Agit après l'égaliseur utilisateur"
                    checked={v.calEnabled}
                    accent="ice"
                    disabled={!interactive}
                    onChange={v.setCalEnabled}
                />
                <Row
                    icon="mic"
                    title="Mesurer avec le téléphone"
                    sub="Bruit rose et micro, 10 secondes"
                    chevron
                    disabled={!interactive}
                    onClick={onMeasure}
                />
                <Row
                    icon="upload"
                    title="Importer un fichier REW"
                    sub="EQ → Export filter settings as text (.txt)"
                    chevron
                    disabled={!interactive}
                    onClick={() => fileRef.current?.click()}
                />
            </Panel>
            <input
                ref={fileRef}
                type="file"
                accept=".txt,.cfg,text/plain"
                hidden
                onChange={(e) => {
                    const input = e.target as HTMLInputElement;
                    const f = input.files?.[0];
                    input.value = "";
                    if (f) void v.importRew(f).then(() => setSel(0));
                }}
            />
            <Panel class="curve-panel">
                <CurveChart params={v.state.p} bands={v.calBands} bandsOnly tone="ice" selectedIdx={sel} onSelect={setSel} />
                <Peq15Editor
                    bands={v.calBands}
                    selectedIdx={sel}
                    gainMax={18}
                    accent="ice"
                    disabled={!interactive}
                    onSelect={setSel}
                    onChange={(i, patch) => v.changeBand("cal", i, patch)}
                />
                <div class="panel-foot">
                    <span class="hint">Sauvegardée automatiquement dans l'enceinte</span>
                    <button
                        class="text-btn"
                        disabled={!interactive}
                        onClick={() => window.confirm("Effacer la calibration ?") && v.resetBank("cal")}
                    >
                        <Icon name="reset" size={16} /> Effacer
                    </button>
                </div>
            </Panel>
        </main>
    );
}

function SoundsPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const s = v.sound;
    const can = v.interactive && !!s?.on;
    return (
        <main class="screen">
            <PageHeader title="Sons de l'enceinte" onBack={onBack} sub="Signaux joués par l'enceinte elle-même" />
            {s === null ? (
                <p class="note warn">Mettez à jour l'enceinte pour régler ses sons.</p>
            ) : s === undefined ? (
                <p class="note">Lecture des réglages de l'enceinte…</p>
            ) : (
                <>
                    <Panel class="list">
                        <ToggleRow
                            icon="bell"
                            title="Sons activés"
                            sub="Démarrage, arrêt, connexion et appairage"
                            checked={s.on}
                            disabled={!v.interactive}
                            onChange={v.setSoundOn}
                        />
                    </Panel>
                    <Panel class="pad">
                        <Slider
                            label="Volume des sons"
                            min={0}
                            max={100}
                            step={5}
                            def={50}
                            unit="%"
                            value={s.vol}
                            disabled={!can}
                            onChange={v.setSoundVol}
                        />
                    </Panel>
                    <Section title="Écouter">
                        <Panel class="list">
                            {SYSTEM_SOUNDS.map(([id, label]) => (
                                <Row key={id} icon="play" title={label} disabled={!can} onClick={() => v.playSound(id)} />
                            ))}
                        </Panel>
                    </Section>
                </>
            )}
        </main>
    );
}

function DspPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const { state, interactive } = v;
    return (
        <main class="screen">
            <PageHeader title="Moteur de graves" onBack={onBack} sub="Psycho-acoustique & AGC : extraction, harmoniques, contrôle dynamique" />
            <p class="note">Tout réglage ici sort des préréglages : le mode « Personnalisé » devient actif.</p>
            <Panel class="curve-panel">
                <CurveChart params={state.p} eqMode={v.eqMode} bands={v.peqBands} showBass tone="gold" />
            </Panel>
            {DSP_GROUPS.map((g) => (
                <Section key={g.title} title={g.title.replace(/^\d+\.\s*/, "")}>
                    <Panel class="pad">
                        {g.params.map((p) => (
                            <Slider
                                key={p.key}
                                label={p.label}
                                code={p.key}
                                hint={p.hint}
                                min={p.min}
                                max={p.max}
                                step={p.step}
                                def={p.def}
                                unit={p.unit}
                                accent="ice"
                                value={state.p[p.key]}
                                disabled={!interactive}
                                onChange={(x) => v.setParam(p.key, x)}
                            />
                        ))}
                    </Panel>
                </Section>
            ))}
        </main>
    );
}

function CodecPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const { state, interactive } = v;
    return (
        <main class="screen">
            <PageHeader title="Codec ES8388" onBack={onBack} />
            <Panel class="pad">
                <label class="field">
                    <span>Sortie</span>
                    <select
                        value={CODEC_OUT_VALUES[state.c.out] ?? "both"}
                        disabled={!interactive}
                        onChange={(e) => v.exec(`codec_out ${(e.target as HTMLSelectElement).value}`)}
                    >
                        <option value="both">OUT1 + OUT2</option>
                        <option value="out1">OUT1 seule</option>
                        <option value="out2">OUT2 seule</option>
                    </select>
                </label>
            </Panel>
            <Panel class="list">
                <label class="row">
                    <span class="row-text">
                        <span class="row-title">Couper le DAC</span>
                        <span class="row-sub">Silence matériel immédiat</span>
                    </span>
                    <Switch
                        checked={state.c.m === 1}
                        disabled={!interactive}
                        accent="danger"
                        onChange={(on) => v.setCodecFlag("m", on)}
                    />
                </label>
                <label class="row">
                    <span class="row-text">
                        <span class="row-title">Contourner le DSP</span>
                        <span class="row-sub">Signal brut, sans aucun traitement</span>
                    </span>
                    <Switch
                        checked={state.p.bypass >= 0.5}
                        disabled={!interactive}
                        accent="danger"
                        onChange={(on) => v.setFlag("bypass", on)}
                    />
                </label>
            </Panel>
        </main>
    );
}

function ConsolePage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const [cmd, setCmd] = useState("");
    const [hist, setHist] = useState<string[]>([]);
    const [hi, setHi] = useState(-1);
    const logRef = useRef<HTMLPreElement>(null);

    useEffect(() => {
        if (logRef.current) logRef.current.scrollTop = logRef.current.scrollHeight;
    }, [v.logs]);

    const send = () => {
        const t = cmd.trim();
        if (!t) return;
        v.consoleSend(t);
        setHist((h) => [t, ...h.slice(0, 39)]);
        setHi(-1);
        setCmd("");
    };

    return (
        <main class="screen">
            <PageHeader title="Console" onBack={onBack} sub="help, list, media, avol 40, tone 440 2000…" />
            <pre ref={logRef} class="console-log">
                {v.logs.length ? v.logs.join("\n") : "Aucun échange pour l'instant."}
            </pre>
            <div class="inline-form">
                <input
                    type="text"
                    class="mono"
                    value={cmd}
                    placeholder="Commande"
                    autoCapitalize="off"
                    autoCorrect="off"
                    spellcheck={false}
                    disabled={!v.interactive}
                    onInput={(e) => setCmd((e.target as HTMLInputElement).value)}
                    onKeyDown={(e) => {
                        if (e.key === "Enter") send();
                        else if (e.key === "ArrowUp" && hist.length) {
                            e.preventDefault();
                            const n = Math.min(hist.length - 1, hi + 1);
                            setHi(n);
                            setCmd(hist[n]);
                        } else if (e.key === "ArrowDown") {
                            e.preventDefault();
                            const n = Math.max(-1, hi - 1);
                            setHi(n);
                            setCmd(n >= 0 ? hist[n] : "");
                        }
                    }}
                />
                <button class="primary-btn compact" disabled={!v.interactive || !cmd.trim()} onClick={send}>
                    Envoyer
                </button>
            </div>
        </main>
    );
}
