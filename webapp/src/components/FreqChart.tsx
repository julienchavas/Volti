import { useMemo } from "preact/hooks";
import { computeBandsOnlyCurve, computeResponseCurves, CurvePoint } from "../dsp/biquadCurve";
import { DspParams, EqMode, PeqBand } from "../types/volti";

interface Props {
    params: DspParams;
    eqMode?: EqMode;
    peqBands?: PeqBand[];
    selectedBandIdx?: number;
    onSelectBand?: (idx: number) => void;
    calibrationOnly?: boolean;
    calEnabled?: boolean;
}

const GRID_FREQS = [60, 250, 1000, 3500, 10000];
const GRID_DBS = [-12, -6, 0, 6, 12];

export function FreqChart({
    params,
    eqMode = "simple",
    peqBands,
    selectedBandIdx = 0,
    onSelectBand,
    calibrationOnly = false,
    calEnabled = true,
}: Props) {
    const W = 420;
    const H = 210;
    const PAD_L = 38;
    const PAD_R = 12;
    const PAD_T = 16;
    const PAD_B = 28;

    const plotW = W - PAD_L - PAD_R;
    const plotH = H - PAD_T - PAD_B;

    const xOf = (f: number) =>
        PAD_L + ((Math.log10(f) - Math.log10(20)) / (Math.log10(20000) - Math.log10(20))) * plotW;
    const yOf = (db: number) => PAD_T + ((15 - db) / 30) * plotH;

    const buildLine = (pts: CurvePoint[]) =>
        "M " + pts.map((pt) => `${xOf(pt.f).toFixed(1)},${yOf(pt.db).toFixed(1)}`).join(" L ");

    const comfortOn = params.comfort >= 0.5;
    const bypassed = params.bypass >= 0.5;

    const paths = useMemo(() => {
        if (calibrationOnly) {
            const calPts = computeBandsOnlyCurve(peqBands ?? [], 160);
            const mainLine = buildLine(calPts);
            const zeroY = yOf(0).toFixed(1);
            const mainArea = `${mainLine} L ${xOf(20000).toFixed(1)},${zeroY} L ${xOf(20).toFixed(1)},${zeroY} Z`;
            return {
                mainLine,
                mainArea,
                comfortPreviewLine: "",
                comfortPocketArea: "",
                dynBassLine: "",
            };
        }
        const { noComfortPts, withComfortPts, withDynBassPts } = computeResponseCurves(params, 160, eqMode, peqBands);
        const mainPts = comfortOn ? withComfortPts : noComfortPts;
        const mainLine = buildLine(mainPts);
        const zeroY = yOf(0).toFixed(1);
        const mainArea = `${mainLine} L ${xOf(20000).toFixed(1)},${zeroY} L ${xOf(20).toFixed(1)},${zeroY} Z`;

        const comfortPreviewLine = buildLine(withComfortPts);
        const dynBassLine = buildLine(withDynBassPts);

        // Polygone entre la courbe sans confort et la courbe avec confort
        const upper = noComfortPts.map((pt) => `${xOf(pt.f).toFixed(1)},${yOf(pt.db).toFixed(1)}`);
        const lower = [...withComfortPts]
            .reverse()
            .map((pt) => `${xOf(pt.f).toFixed(1)},${yOf(pt.db).toFixed(1)}`);
        const comfortPocketArea = `M ${upper.join(" L ")} L ${lower.join(" L ")} Z`;

        return { mainLine, mainArea, comfortPreviewLine, comfortPocketArea, dynBassLine };
    }, [
        params.sub_freq,
        params.eq_bass,
        params.eq_mid,
        params.eq_treble,
        params.comfort,
        params.comfort_db,
        params.comfort_freq,
        params.bass_freq,
        params.bass_gain,
        params.bypass,
        eqMode,
        peqBands,
        calibrationOnly,
    ]);

    const comfortX = xOf(params.comfort_freq);

    if (calibrationOnly) {
        return (
            <div class="analyzer-box">
                <div class="analyzer-legend">
                    <span class="leg-item">
                        <i class="dot ice" />
                        {calEnabled ? "Correction acoustique REW active" : "Aperçu REW (Calibration inactive)"}
                    </span>
                </div>
                <svg viewBox={`0 0 ${W} ${H}`} class="freq-svg" aria-label="Courbe de calibration REW">
                    <defs>
                        <linearGradient id="calIceFill" x1="0" y1="0" x2="0" y2="1">
                            <stop offset="0%" stopColor="#38bdf8" stopOpacity="0.28" />
                            <stop offset="100%" stopColor="#38bdf8" stopOpacity="0.02" />
                        </linearGradient>
                    </defs>
                    {GRID_DBS.map((db) => (
                        <g key={db}>
                            <line
                                x1={PAD_L}
                                x2={W - PAD_R}
                                y1={yOf(db)}
                                y2={yOf(db)}
                                stroke={db === 0 ? "#64748b" : "#252e40"}
                                strokeWidth={db === 0 ? 1.2 : 1}
                                strokeDasharray={db === 0 ? undefined : "3 3"}
                            />
                            <text x={PAD_L - 7} y={yOf(db) + 3} textAnchor="end" class="svg-label">
                                {db > 0 ? `+${db}` : db}
                            </text>
                        </g>
                    ))}
                    {GRID_FREQS.map((f) => (
                        <g key={f}>
                            <line x1={xOf(f)} x2={xOf(f)} y1={PAD_T} y2={H - PAD_B} stroke="#252e40" strokeWidth={1} />
                            <text x={xOf(f)} y={H - 9} textAnchor="middle" class="svg-label">
                                {f >= 1000 ? `${f / 1000}k` : f}
                            </text>
                        </g>
                    ))}
                    <path d={paths.mainArea} fill="url(#calIceFill)" />
                    <path
                        d={paths.mainLine}
                        fill="none"
                        stroke="#38bdf8"
                        strokeOpacity={calEnabled ? 1 : 0.55}
                        strokeDasharray={calEnabled ? undefined : "6 4"}
                        strokeWidth={3}
                        strokeLinejoin="round"
                    />
                    {peqBands &&
                        peqBands.map((b, idx) => {
                            const cx = xOf(Math.max(20, Math.min(20000, b.freq)));
                            const cy = yOf(Math.max(-15, Math.min(15, b.gain)));
                            const sel = idx === selectedBandIdx;
                            return (
                                <g
                                    key={b.id}
                                    class={`freq-node ${sel ? "selected" : ""} ${!b.enabled ? "off" : ""}`}
                                    onClick={() => onSelectBand?.(idx)}
                                >
                                    {sel && <circle cx={cx} cy={cy} r={11} class="freq-node-halo" />}
                                    <circle cx={cx} cy={cy} r={sel ? 6 : 4.2} class="freq-node-dot" />
                                    {sel && (
                                        <text x={cx} y={Math.max(PAD_T + 10, cy - 11)} textAnchor="middle" class="freq-node-lbl">
                                            {b.id}
                                        </text>
                                    )}
                                </g>
                            );
                        })}
                </svg>
            </div>
        );
    }

    return (
        <div class="analyzer-box">
            <div class="analyzer-legend">
                <span class="leg-item">
                    <i class="dot gold" /> Réponse active
                </span>
                <span class="leg-item">
                    <i class="dot emerald" />
                    {comfortOn
                        ? `Confort ON (-${params.comfort_db} dB @ ${(params.comfort_freq / 1000).toFixed(2)} kHz)`
                        : `Aperçu Confort (-${params.comfort_db} dB)`}
                </span>
                {params.bass_gain > 0.1 && (
                    <span class="leg-item">
                        <i class="dot ice" /> Dynamic Bass (+{params.bass_gain} dB)
                    </span>
                )}
            </div>

            <svg viewBox={`0 0 ${W} ${H}`} class="freq-svg" aria-label="Analyseur de réponse fréquentielle">
                <defs>
                    <linearGradient id="sonyGoldFill" x1="0" y1="0" x2="0" y2="1">
                        <stop offset="0%" stopColor="#e2b857" stopOpacity="0.26" />
                        <stop offset="100%" stopColor="#e2b857" stopOpacity="0.01" />
                    </linearGradient>
                    <linearGradient id="comfortShade" x1="0" y1="0" x2="0" y2="1">
                        <stop offset="0%" stopColor="#10b981" stopOpacity="0.34" />
                        <stop offset="100%" stopColor="#10b981" stopOpacity="0.08" />
                    </linearGradient>
                </defs>

                {GRID_DBS.map((db) => (
                    <g key={db}>
                        <line
                            x1={PAD_L}
                            x2={W - PAD_R}
                            y1={yOf(db)}
                            y2={yOf(db)}
                            stroke={db === 0 ? "#64748b" : "#252e40"}
                            strokeWidth={db === 0 ? 1.2 : 1}
                            strokeDasharray={db === 0 ? undefined : "3 3"}
                        />
                        <text x={PAD_L - 7} y={yOf(db) + 3} textAnchor="end" class="svg-label">
                            {db > 0 ? `+${db}` : db}
                        </text>
                    </g>
                ))}

                {GRID_FREQS.map((f) => (
                    <g key={f}>
                        <line x1={xOf(f)} x2={xOf(f)} y1={PAD_T} y2={H - PAD_B} stroke="#252e40" strokeWidth={1} />
                        <text x={xOf(f)} y={H - 9} textAnchor="middle" class="svg-label">
                            {f >= 1000 ? `${f / 1000}k` : f}
                        </text>
                    </g>
                ))}

                {/* Repère vertical de fréquence anti-agression */}
                {!bypassed && params.comfort_db > 0 && (
                    <line
                        x1={comfortX}
                        x2={comfortX}
                        y1={PAD_T}
                        y2={H - PAD_B}
                        stroke="#10b981"
                        strokeOpacity={comfortOn ? 0.55 : 0.25}
                        strokeWidth={1.2}
                        strokeDasharray="2 3"
                    />
                )}

                {bypassed ? (
                    <line x1={PAD_L} x2={W - PAD_R} y1={yOf(0)} y2={yOf(0)} stroke="#ef4444" strokeWidth={2.2} />
                ) : (
                    <>
                        {/* Enveloppe indicative du Dynamic Bass */}
                        {params.bass_gain > 0.1 && (
                            <path
                                d={paths.dynBassLine}
                                fill="none"
                                stroke="#38bdf8"
                                strokeOpacity={0.75}
                                strokeWidth={1.8}
                                strokeDasharray="4 4"
                            />
                        )}

                        {/* Zone d'atténuation anti-agression ou aperçu pointillé */}
                        {params.comfort_db > 0 &&
                            (comfortOn ? (
                                <path d={paths.comfortPocketArea} fill="url(#comfortShade)" />
                            ) : (
                                <path
                                    d={paths.comfortPreviewLine}
                                    fill="none"
                                    stroke="#10b981"
                                    strokeOpacity={0.85}
                                    strokeWidth={1.8}
                                    strokeDasharray="5 4"
                                />
                            ))}

                        {/* Courbe principale */}
                        <path d={paths.mainArea} fill="url(#sonyGoldFill)" />
                        <path
                            d={paths.mainLine}
                            fill="none"
                            stroke="#e2b857"
                            strokeWidth={3}
                            strokeLinejoin="round"
                        />

                        {/* Poignées interactives 15 bandes */}
                        {eqMode === "peq15" &&
                            peqBands &&
                            peqBands.map((b, idx) => {
                                const cx = xOf(Math.max(20, Math.min(20000, b.freq)));
                                const cy = yOf(Math.max(-15, Math.min(15, b.gain)));
                                const sel = idx === selectedBandIdx;
                                if (calibrationOnly) {
        return (
            <div class="analyzer-box">
                <div class="analyzer-legend">
                    <span class="leg-item">
                        <i class="dot ice" />
                        {calEnabled ? "Correction acoustique REW active" : "Aperçu REW (Calibration inactive)"}
                    </span>
                </div>
                <svg viewBox={`0 0 ${W} ${H}`} class="freq-svg" aria-label="Courbe de calibration REW">
                    <defs>
                        <linearGradient id="calIceFill" x1="0" y1="0" x2="0" y2="1">
                            <stop offset="0%" stopColor="#38bdf8" stopOpacity="0.28" />
                            <stop offset="100%" stopColor="#38bdf8" stopOpacity="0.02" />
                        </linearGradient>
                    </defs>
                    {GRID_DBS.map((db) => (
                        <g key={db}>
                            <line
                                x1={PAD_L}
                                x2={W - PAD_R}
                                y1={yOf(db)}
                                y2={yOf(db)}
                                stroke={db === 0 ? "#64748b" : "#252e40"}
                                strokeWidth={db === 0 ? 1.2 : 1}
                                strokeDasharray={db === 0 ? undefined : "3 3"}
                            />
                            <text x={PAD_L - 7} y={yOf(db) + 3} textAnchor="end" class="svg-label">
                                {db > 0 ? `+${db}` : db}
                            </text>
                        </g>
                    ))}
                    {GRID_FREQS.map((f) => (
                        <g key={f}>
                            <line x1={xOf(f)} x2={xOf(f)} y1={PAD_T} y2={H - PAD_B} stroke="#252e40" strokeWidth={1} />
                            <text x={xOf(f)} y={H - 9} textAnchor="middle" class="svg-label">
                                {f >= 1000 ? `${f / 1000}k` : f}
                            </text>
                        </g>
                    ))}
                    <path d={paths.mainArea} fill="url(#calIceFill)" />
                    <path
                        d={paths.mainLine}
                        fill="none"
                        stroke="#38bdf8"
                        strokeOpacity={calEnabled ? 1 : 0.55}
                        strokeDasharray={calEnabled ? undefined : "6 4"}
                        strokeWidth={3}
                        strokeLinejoin="round"
                    />
                    {peqBands &&
                        peqBands.map((b, idx) => {
                            const cx = xOf(Math.max(20, Math.min(20000, b.freq)));
                            const cy = yOf(Math.max(-15, Math.min(15, b.gain)));
                            const sel = idx === selectedBandIdx;
                            return (
                                <g
                                    key={b.id}
                                    class={`freq-node ${sel ? "selected" : ""} ${!b.enabled ? "off" : ""}`}
                                    onClick={() => onSelectBand?.(idx)}
                                >
                                    {sel && <circle cx={cx} cy={cy} r={11} class="freq-node-halo" />}
                                    <circle cx={cx} cy={cy} r={sel ? 6 : 4.2} class="freq-node-dot" />
                                    {sel && (
                                        <text x={cx} y={Math.max(PAD_T + 10, cy - 11)} textAnchor="middle" class="freq-node-lbl">
                                            {b.id}
                                        </text>
                                    )}
                                </g>
                            );
                        })}
                </svg>
            </div>
        );
    }

    return (
                                    <g
                                        key={b.id}
                                        class={`freq-node ${sel ? "selected" : ""} ${!b.enabled ? "off" : ""}`}
                                        onClick={() => onSelectBand?.(idx)}
                                    >
                                        {sel && <circle cx={cx} cy={cy} r={11} class="freq-node-halo" />}
                                        <circle cx={cx} cy={cy} r={sel ? 6 : 4.2} class="freq-node-dot" />
                                        {sel && (
                                            <text x={cx} y={Math.max(PAD_T + 10, cy - 11)} textAnchor="middle" class="freq-node-lbl">
                                                {b.id}
                                            </text>
                                        )}
                                    </g>
                                );
                            })}
                    </>
                )}
            </svg>
        </div>
    );
}