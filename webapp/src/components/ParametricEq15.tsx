import { PeqBand, PeqFilterType } from "../types/volti";
import { ParamSlider } from "./ParamSlider";

interface Props {
    bands: PeqBand[];
    selectedIdx: number;
    disabled?: boolean;
    gainMax?: number;
    note?: string;
    onSelectBand: (idx: number) => void;
    onChangeBand: (idx: number, patch: Partial<PeqBand>) => void;
    onResetAll: () => void;
}

function fmtFreq(hz: number): string {
    if (hz >= 1000) {
        const k = hz / 1000;
        return `${Number.isInteger(k) ? k : k.toFixed(1)}k`;
    }
    return String(Math.round(hz));
}

function freqToSlider(hz: number): number {
    const clamped = Math.max(20, Math.min(20000, hz));
    return Math.round(((Math.log10(clamped) - Math.log10(20)) / (Math.log10(20000) - Math.log10(20))) * 1000);
}

function sliderToFreq(pos: number): number {
    const f = Math.pow(10, Math.log10(20) + (pos / 1000) * (Math.log10(20000) - Math.log10(20)));
    if (f < 100) return Math.round(f);
    if (f < 1000) return Math.round(f / 5) * 5;
    if (f < 5000) return Math.round(f / 25) * 25;
    return Math.round(f / 100) * 100;
}

function qLabel(q: number): string {
    if (q <= 0.9) return "Large";
    if (q <= 2.5) return "Moyen";
    return "Étroit";
}

export function ParametricEq15({
    bands,
    selectedIdx,
    disabled,
    gainMax = 12,
    note,
    onSelectBand,
    onChangeBand,
    onResetAll,
}: Props) {
    const band = bands[selectedIdx] ?? bands[0];
    const freqPos = freqToSlider(band.freq);
    const freqPct = (freqPos / 1000) * 100;

    return (
        <div class="peq15-wrap">
            {/* Bandeau compact des 15 bandes */}
            <div class="peq-strip" role="listbox" aria-label="Sélection des 15 bandes">
                {bands.map((b, idx) => {
                    const selected = idx === selectedIdx;
                    const magPct = Math.min(50, (Math.abs(b.gain) / gainMax) * 50);
                    const isPos = b.gain >= 0;
                    return (
                        <button
                            key={b.id}
                            type="button"
                            class={`peq-band-btn ${selected ? "selected" : ""} ${!b.enabled ? "off" : ""}`}
                            onClick={() => onSelectBand(idx)}
                            aria-selected={selected}
                        >
                            <span class="peq-db-val">
                                {b.gain > 0 ? `+${b.gain}` : b.gain}
                            </span>
                            <span class="peq-bar-track">
                                <span class="peq-bar-zero" />
                                <span
                                    class={`peq-bar-fill ${isPos ? "pos" : "neg"}`}
                                    style={{
                                        height: `${magPct}%`,
                                        bottom: isPos ? "50%" : "auto",
                                        top: isPos ? "auto" : "50%",
                                    }}
                                />
                            </span>
                            <span class="peq-freq-lbl">{fmtFreq(b.freq)}</span>
                        </button>
                    );
                })}
            </div>

            {/* Inspecteur de précision de la bande sélectionnée */}
            <div class="peq-inspector">
                <div class="peq-insp-head">
                    <div>
                        <span class="section-eyebrow">BANDE #{band.id}</span>
                        <strong>{Math.round(band.freq)} Hz</strong>
                    </div>
                    <div class="row-actions">
                        <button
                            type="button"
                            class={`pill-toggle ${band.enabled ? "emerald-on" : ""}`}
                            disabled={disabled}
                            onClick={() => onChangeBand(selectedIdx, { enabled: !band.enabled })}
                        >
                            {band.enabled ? "Active" : "Coupée"}
                        </button>
                        <button
                            type="button"
                            class="ghost-btn small"
                            disabled={disabled}
                            onClick={() => onChangeBand(selectedIdx, { gain: 0, q: 1.4 })}
                        >
                            0 dB
                        </button>
                    </div>
                </div>

                <div class="peq-type-row" role="group" aria-label="Type de filtre">
                    {(["pk", "ls", "hs"] as PeqFilterType[]).map((t) => (
                        <button
                            key={t}
                            type="button"
                            class={`seg-btn ${band.type === t ? "selected" : ""}`}
                            disabled={disabled}
                            onClick={() => onChangeBand(selectedIdx, { type: t })}
                        >
                            {t === "pk" ? "Peaking (PK)" : t === "ls" ? "Low-Shelf (LS)" : "High-Shelf (HS)"}
                        </button>
                    ))}
                </div>

                <ParamSlider
                    label="Gain"
                    code={`band_${band.id}`}
                    min={-gainMax}
                    max={gainMax}
                    step={0.5}
                    value={band.gain}
                    defaultValue={0}
                    unit="dB"
                    accent="gold"
                    disabled={disabled || !band.enabled}
                    onChange={(gain) => onChangeBand(selectedIdx, { gain })}
                />

                <div class="param accent-gold">
                    <div class="param-head">
                        <div class="param-title-wrap">
                            <span class="param-label">Fréquence centrale</span>
                            <span class="param-code">20 – 20k</span>
                        </div>
                        <span class="param-val">{Math.round(band.freq)} Hz</span>
                    </div>
                    <div class="slider-track-wrap">
                        <input
                            type="range"
                            min={0}
                            max={1000}
                            step={1}
                            value={freqPos}
                            disabled={disabled || !band.enabled}
                            style={{ "--pct": `${freqPct}%` } as Record<string, string>}
                            onInput={(e) => {
                                const pos = parseInt((e.target as HTMLInputElement).value, 10);
                                onChangeBand(selectedIdx, { freq: sliderToFreq(pos) });
                            }}
                        />
                    </div>
                </div>

                <ParamSlider
                    label={`Facteur Q (${qLabel(band.q)})`}
                    code="Q"
                    min={0.3}
                    max={12.0}
                    step={0.1}
                    value={band.q}
                    defaultValue={1.4}
                    unit=""
                    accent="ice"
                    disabled={disabled || !band.enabled}
                    onChange={(q) => onChangeBand(selectedIdx, { q })}
                />

                <div class="peq-footer">
                    <span class="peq-note">
                        {note ?? "Synchronisé en direct avec le DSP de l'enceinte."}
                    </span>
                    <button type="button" class="ghost-btn small" disabled={disabled} onClick={onResetAll}>
                        Tout à 0 dB
                    </button>
                </div>
            </div>
        </div>
    );
}
