import { PeqBand, PeqFilterType } from "../types/volti";
import { Segmented, Slider, Switch } from "../ui/kit";

interface Props {
    bands: PeqBand[];
    selectedIdx: number;
    gainMax?: number;
    disabled?: boolean;
    accent?: "gold" | "ice";
    onSelect: (idx: number) => void;
    onChange: (idx: number, patch: Partial<PeqBand>) => void;
}

const fmtF = (hz: number) => (hz >= 1000 ? `${+(hz / 1000).toFixed(hz % 1000 ? 1 : 0)}k`.replace(".", ",") : `${Math.round(hz)}`);
const LOG20 = Math.log10(20);
const toPos = (hz: number) => ((Math.log10(Math.max(20, Math.min(20000, hz))) - LOG20) / 3) * 1000;
const toHz = (pos: number) => {
    const f = Math.pow(10, LOG20 + (pos / 1000) * 3);
    if (f < 100) return Math.round(f);
    if (f < 1000) return Math.round(f / 5) * 5;
    if (f < 5000) return Math.round(f / 25) * 25;
    return Math.round(f / 100) * 100;
};

/** Éditeur 15 bandes : bandeau de sélection + inspecteur de la bande active. */
export function Peq15Editor({ bands, selectedIdx, gainMax = 12, disabled, accent = "gold", onSelect, onChange }: Props) {
    const b = bands[selectedIdx] ?? bands[0];
    const off = disabled || !b.enabled;

    return (
        <div class="peq">
            <div class="peq-strip" role="listbox" aria-label="Bandes">
                {bands.map((band, i) => {
                    const h = Math.min(50, (Math.abs(band.gain) / gainMax) * 50);
                    return (
                        <button
                            key={band.id}
                            role="option"
                            aria-selected={i === selectedIdx}
                            class={`peq-cell ${i === selectedIdx ? "sel" : ""} ${band.enabled ? "" : "off"}`}
                            onClick={() => onSelect(i)}
                        >
                            <span class="peq-bar">
                                <i
                                    class={band.gain >= 0 ? "up" : "down"}
                                    style={{ height: `${h}%`, [band.gain >= 0 ? "bottom" : "top"]: "50%" }}
                                />
                            </span>
                            <span class="peq-f">{i % 2 === 0 ? fmtF(band.freq) : ""}</span>
                        </button>
                    );
                })}
            </div>

            <div class="peq-inspector">
                <div class="peq-insp-head">
                    <strong>
                        Bande {b.id} <span>· {Math.round(b.freq)} Hz</span>
                    </strong>
                    <Switch
                        checked={b.enabled}
                        disabled={disabled}
                        accent={accent}
                        onChange={(v) => onChange(selectedIdx, { enabled: v })}
                    />
                </div>
                <Segmented<PeqFilterType>
                    label="Type de filtre"
                    value={b.type}
                    disabled={off}
                    onChange={(t) => onChange(selectedIdx, { type: t })}
                    options={[
                        { value: "pk", label: "Cloche" },
                        { value: "ls", label: "Plateau grave" },
                        { value: "hs", label: "Plateau aigu" },
                    ]}
                />
                <Slider
                    label="Gain"
                    min={-gainMax}
                    max={gainMax}
                    step={0.5}
                    value={b.gain}
                    def={0}
                    detent={0}
                    unit="dB"
                    accent={accent}
                    disabled={off}
                    onChange={(gain) => onChange(selectedIdx, { gain })}
                />
                <Slider
                    label="Fréquence"
                    min={0}
                    max={1000}
                    step={1}
                    value={toPos(b.freq)}
                    format={() => `${Math.round(b.freq)}`}
                    unit="Hz"
                    accent={accent}
                    disabled={off}
                    onChange={(pos) => onChange(selectedIdx, { freq: toHz(pos) })}
                />
                <Slider
                    label="Largeur (Q)"
                    min={0.3}
                    max={12}
                    step={0.1}
                    value={b.q}
                    def={1.4}
                    accent={accent}
                    disabled={off}
                    onChange={(q) => onChange(selectedIdx, { q })}
                />
            </div>
        </div>
    );
}
