import { useEffect, useRef, useState } from "preact/hooks";
import { CurveChart } from "../components/CurveChart";
import { Peq15Editor } from "../components/Peq15Editor";
import type { Volti } from "../state/useVolti";
import { CODEC_OUT_VALUES, DSP_GROUPS } from "../types/volti";
import { Icon } from "../ui/icons";
import { PageHeader, Panel, Row, Section, Segmented, Slider, SoonRow, Switch, ToggleRow } from "../ui/kit";

export type SettingsPage = "home" | "name" | "lights" | "limits" | "cal" | "dsp" | "codec" | "console";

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
    if (page === "lights") return <LightsPage onBack={back} />;
    if (page === "limits") return <LimitsPage v={v} onBack={back} />;
    if (page === "cal") return <CalPage v={v} onBack={back} />;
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
                    <Row icon="light" title="Lumières" sub="Témoin et animation LED" chevron onClick={() => setPage("lights")} />
                    <SoonRow id="standby" icon="power" />
                    <SoonRow id="sounds" icon="bell" />
                </Panel>
            </Section>

            <Section title="Système">
                <Panel class="list">
                    <SoonRow id="wizard" icon="wand" />
                    <SoonRow id="multi" icon="speakers" />
                    <SoonRow id="ota" icon="upload" />
                    <SoonRow id="security" icon="lock" />
                </Panel>
            </Section>

            <Section title="Mode Expert">
                <Panel class="list">
                    <ToggleRow
                        icon="chip"
                        title="Afficher les réglages avancés"
                        sub="Égaliseur 15 bandes, calibration, DSP, codec, console"
                        checked={v.expert}
                        accent="ice"
                        onChange={v.setExpert}
                    />
                    {v.expert && (
                        <>
                            <Row icon="level" title="Limites de niveau" sub="Plafonds DSP et codec" chevron onClick={() => setPage("limits")} />
                            <Row icon="ruler" title="Calibration de la pièce" sub="Import REW, 15 bandes" chevron onClick={() => setPage("cal")} />
                            <Row icon="wand" title="Moteur de graves" sub="Psycho-acoustique & AGC" chevron onClick={() => setPage("dsp")} />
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
                <p class="version">Volti · application v2 (aperçu)</p>
            </Section>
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

/** Emplacement réservé : contrôle LED (étude de faisabilité dans CONTEXT.md §5). */
function LightsPage({ onBack }: { onBack: () => void }) {
    const swatches = ["#e2b857", "#10b981", "#38bdf8", "#f3f5f8", "#ef4444"];
    return (
        <main class="screen">
            <PageHeader title="Lumières" onBack={onBack} />
            <div class="led-preview" aria-hidden="true">
                {Array.from({ length: 24 }, (_, i) => (
                    <i key={i} style={{ animationDelay: `${(i % 12) * 70}ms` }} />
                ))}
            </div>
            <p class="soon-banner">
                <span class="soon-tag">Bientôt</span>
                Nécessite le bandeau LED prévu sur la prochaine version de la carte.
            </p>
            <Panel class="list is-preview">
                <SoonRow id="ledStatus" icon="light" />
                <SoonRow id="ledFx" icon="meter" />
            </Panel>
            <Section title="Aperçu des réglages">
                <Panel class="pad is-preview">
                    <Segmented
                        label="Mode lumineux"
                        value="music"
                        disabled
                        onChange={() => {}}
                        options={[
                            { value: "off", label: "Éteint" },
                            { value: "status", label: "Témoin" },
                            { value: "music", label: "Musique" },
                        ]}
                    />
                    <Slider label="Luminosité" min={0} max={100} step={1} value={30} unit="%" disabled onChange={() => {}} />
                    <div class="swatches">
                        {swatches.map((c) => (
                            <i key={c} style={{ background: c }} />
                        ))}
                    </div>
                </Panel>
            </Section>
        </main>
    );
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

function CalPage({ v, onBack }: { v: Volti; onBack: () => void }) {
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
                    icon="upload"
                    title="Importer un fichier REW"
                    sub="EQ → Export filter settings as text (.txt)"
                    chevron
                    disabled={!interactive}
                    onClick={() => fileRef.current?.click()}
                />
                <SoonRow id="autoCal" icon="wand" />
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
