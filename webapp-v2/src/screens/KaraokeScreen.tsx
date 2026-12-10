import type { Volti } from "../state/useVolti";
import { CODEC_IN_VALUES } from "../types/volti";
import { Panel, Section, Slider, SoonRow, ToggleRow } from "../ui/kit";

/** Onglet Karaoké : mélange musique / micro, écho, et futures aides au chant. */
export function KaraokeScreen({ v }: { v: Volti }) {
    const { state, interactive, expert } = v;
    const mixActive = state.src === 3;
    const es8388 = state.codec === "es8388";

    return (
        <main class="screen">
            <header class="screen-title">
                <h1>Karaoké</h1>
                <p>Mélangez la musique Bluetooth et un micro branché sur l'entrée AUX.</p>
            </header>

            <Panel class="list">
                <ToggleRow
                    icon="mic"
                    title="Mode karaoké"
                    sub={mixActive ? "Musique et micro mélangés" : "Active la source « Mix »"}
                    checked={mixActive}
                    disabled={!interactive}
                    onChange={(on) => v.setSource(on ? 3 : 0, on ? "mix" : "auto")}
                />
            </Panel>

            <Section title="Niveaux">
                <div class="sliders">
                    <Slider
                        label="Musique"
                        min={0}
                        max={100}
                        step={1}
                        def={100}
                        unit="%"
                        value={state.p.bt_mix}
                        disabled={!interactive}
                        onChange={(x) => v.setParam("bt_mix", x)}
                    />
                    <Slider
                        label="Micro"
                        min={0}
                        max={200}
                        step={1}
                        def={100}
                        unit="%"
                        value={state.p.aux_mix}
                        disabled={!interactive}
                        onChange={(x) => v.setParam("aux_mix", x)}
                    />
                </div>
            </Section>

            <Section title="Écho">
                <div class="sliders">
                    <Slider
                        label="Intensité"
                        min={0}
                        max={100}
                        step={1}
                        def={0}
                        unit="%"
                        value={state.p.echo_mix}
                        disabled={!interactive}
                        onChange={(x) => v.setParam("echo_mix", x)}
                    />
                    <Slider
                        label="Délai"
                        min={60}
                        max={250}
                        step={5}
                        def={160}
                        unit="ms"
                        value={state.p.echo_ms}
                        disabled={!interactive || state.p.echo_mix <= 0}
                        onChange={(x) => v.setParam("echo_ms", x)}
                    />
                </div>
            </Section>

            <Panel class="list">
                <ToggleRow
                    title="Filtre anti-souffle"
                    sub="Coupe les graves du micro sous 100 Hz (pop, manipulation)"
                    checked={state.p.mic_hpf >= 0.5}
                    disabled={!interactive}
                    onChange={(on) => v.setFlag("mic_hpf", on)}
                />
            </Panel>

            <Section title="Aides au chant">
                <Panel class="list">
                    <SoonRow id="voiceRemoval" icon="voice" />
                    <SoonRow id="ducking" icon="level" />
                    <SoonRow id="antiFeedback" icon="shield" />
                </Panel>
            </Section>

            {expert && es8388 && (
                <Section title="Entrée micro (expert)">
                    <Panel class="pad">
                        <label class="field">
                            <span>Entrée du codec</span>
                            <select
                                value={CODEC_IN_VALUES[state.c.in] ?? "lin1"}
                                disabled={!interactive}
                                onChange={(e) => v.exec(`codec_in ${(e.target as HTMLSelectElement).value}`)}
                            >
                                <option value="lin1">Ligne 1 (Jack / RCA)</option>
                                <option value="lin2">Ligne 2 (XLR / AUX)</option>
                                <option value="diff1">Différentielle 1</option>
                                <option value="diff2">Différentielle 2</option>
                            </select>
                        </label>
                        <Slider
                            label="Préampli"
                            code="codec_pga"
                            min={0}
                            max={24}
                            step={3}
                            def={0}
                            unit="dB"
                            value={state.c.pga}
                            disabled={!interactive}
                            onChange={(x) => v.setCodecLevel("pga", x)}
                        />
                    </Panel>
                    <Panel class="list">
                        <ToggleRow
                            title="Alimentation micro (MICBIAS)"
                            sub="Pour micros électret uniquement"
                            checked={state.c.mb === 1}
                            disabled={!interactive}
                            onChange={(on) => v.setCodecFlag("mb", on)}
                        />
                    </Panel>
                </Section>
            )}
        </main>
    );
}
