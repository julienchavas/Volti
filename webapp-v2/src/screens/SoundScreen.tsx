import { useState } from "preact/hooks";
import { CurveChart } from "../components/CurveChart";
import { Peq15Editor } from "../components/Peq15Editor";
import { BassSelector } from "../components/BassSelector";
import type { Volti } from "../state/useVolti";
import { COMFORT_PARAMS } from "../types/volti";
import { Icon } from "../ui/icons";
import { Fader, Panel, Row, Section, Segmented, Slider, ToggleRow } from "../ui/kit";

/** Onglet Son : courbe, égaliseur, graves, confort, profils perso. */
export function SoundScreen({ v, onOpenEngine }: { v: Volti; onOpenEngine: () => void }) {
    const { state, interactive, expert } = v;
    const [sel, setSel] = useState(8);
    const [newName, setNewName] = useState("");
    const comfortOn = state.p.comfort >= 0.5;
    const peq = expert && v.eqMode === "peq15";

    return (
        <main class="screen">
            <header class="screen-title">
                <h1>Son</h1>
            </header>

            <Panel class="curve-panel">
                <CurveChart
                    params={state.p}
                    eqMode={peq ? "peq15" : "simple"}
                    bands={v.peqBands}
                    showBass
                    selectedIdx={peq ? sel : undefined}
                    onSelect={setSel}
                    height={160}
                />

                {expert && (
                    <Segmented
                        label="Type d'égaliseur"
                        value={v.eqMode}
                        disabled={!interactive}
                        onChange={v.setEqMode}
                        options={[
                            { value: "simple", label: "3 bandes" },
                            { value: "peq15", label: "15 bandes" },
                        ]}
                    />
                )}

                {peq ? (
                    <Peq15Editor
                        bands={v.peqBands}
                        selectedIdx={sel}
                        disabled={!interactive}
                        onSelect={setSel}
                        onChange={(i, patch) => v.changeBand("eq", i, patch)}
                    />
                ) : (
                    <div class="faders">
                        <Fader
                            label="Graves"
                            sub="120 Hz"
                            min={-12}
                            max={12}
                            step={0.5}
                            value={state.p.eq_bass}
                            disabled={!interactive}
                            onChange={(x) => v.setParam("eq_bass", x)}
                        />
                        <Fader
                            label="Médiums"
                            sub="1 kHz"
                            min={-12}
                            max={12}
                            step={0.5}
                            value={state.p.eq_mid}
                            disabled={!interactive}
                            onChange={(x) => v.setParam("eq_mid", x)}
                        />
                        <Fader
                            label="Aigus"
                            sub="6,5 kHz"
                            min={-12}
                            max={12}
                            step={0.5}
                            value={state.p.eq_treble}
                            disabled={!interactive}
                            onChange={(x) => v.setParam("eq_treble", x)}
                        />
                    </div>
                )}

                <div class="panel-foot">
                    <span class="hint">Double appui : retour à 0 dB</span>
                    <button
                        class="text-btn"
                        disabled={!interactive}
                        onClick={() => (peq ? v.resetBank("eq") : v.resetEq3())}
                    >
                        <Icon name="reset" size={16} /> Tout à 0
                    </button>
                </div>
            </Panel>

            <BassSelector v={v} onCustomize={onOpenEngine} />

            <Section title="Confort d'écoute">
                <Panel class="list">
                    <ToggleRow
                        icon="shield"
                        title="Adoucir les aigus agressifs"
                        sub="Atténue la zone 2,5 – 5 kHz, la plus fatigante pour l'oreille"
                        checked={comfortOn}
                        disabled={!interactive}
                        accent="emerald"
                        onChange={(on) => v.setFlag("comfort", on)}
                    />
                </Panel>
                {comfortOn && (
                    <div class="sliders">
                        {COMFORT_PARAMS.map((p) => (
                            <Slider
                                key={p.key}
                                label={p.key === "comfort_db" ? "Intensité" : "Zone ciblée"}
                                min={p.min}
                                max={p.max}
                                step={p.step}
                                def={p.def}
                                unit={p.unit}
                                value={state.p[p.key]}
                                accent="emerald"
                                disabled={!interactive}
                                onChange={(x) => v.setParam(p.key, x)}
                            />
                        ))}
                    </div>
                )}
            </Section>

            {v.fx && (
                <Section title="Image stéréo">
                    <Segmented
                        label="Image stéréo"
                        value={[0, 100, 150].includes(state.p.width) ? state.p.width : null}
                        disabled={!interactive}
                        onChange={(w) => v.setParam("width", w)}
                        options={[
                            { value: 0, label: "Mono" },
                            { value: 100, label: "Normale" },
                            { value: 150, label: "Large" },
                        ]}
                    />
                    {expert && (
                        <div class="sliders">
                            <Slider
                                label="Largeur"
                                code="width"
                                min={0}
                                max={200}
                                step={5}
                                def={100}
                                unit="%"
                                value={state.p.width}
                                disabled={!interactive}
                                onChange={(x) => v.setParam("width", x)}
                            />
                        </div>
                    )}
                </Section>
            )}

            <Section title="Mes profils">
                <div class="inline-form">
                    <input
                        type="text"
                        maxLength={32}
                        placeholder="Nom (ex. Soirée salon)"
                        value={newName}
                        onInput={(e) => setNewName((e.target as HTMLInputElement).value)}
                    />
                    <button
                        class="primary-btn compact"
                        disabled={!newName.trim()}
                        onClick={() => {
                            v.saveProfile(newName);
                            setNewName("");
                        }}
                    >
                        Enregistrer
                    </button>
                </div>
                {v.profiles.length > 0 && (
                    <Panel class="list">
                        {v.profiles.map((p) => (
                            <div key={p.name} class="row">
                                <span class="row-icon">
                                    <Icon name="star" size={18} />
                                </span>
                                <span class="row-text">
                                    <span class="row-title">{p.name}</span>
                                    <span class="row-sub">Créé le {p.createdAt}</span>
                                </span>
                                <button class="text-btn" disabled={!interactive} onClick={() => v.applyProfile(p)}>
                                    Appliquer
                                </button>
                                <button
                                    class="icon-btn danger"
                                    aria-label={`Supprimer ${p.name}`}
                                    onClick={() => {
                                        if (window.confirm(`Supprimer le profil « ${p.name} » ?`)) v.deleteProfile(p.name);
                                    }}
                                >
                                    <Icon name="trash" size={18} />
                                </button>
                            </div>
                        ))}
                    </Panel>
                )}
            </Section>

            {!expert && (
                <Panel class="list">
                    <Row
                        icon="sliders"
                        title="Plus de réglages"
                        sub="Activez le mode Expert dans Réglages pour l'égaliseur 15 bandes"
                    />
                </Panel>
            )}
        </main>
    );
}
