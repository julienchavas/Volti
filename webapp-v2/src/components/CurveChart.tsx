import { useMemo } from "preact/hooks";
import { computeBandsOnlyCurve, computeResponseCurves, CurvePoint } from "../dsp/biquadCurve";
import { DspParams, EqMode, PeqBand } from "../types/volti";

interface Props {
    params: DspParams;
    eqMode?: EqMode;
    bands?: PeqBand[];
    /** Courbe d'une seule banque (calibration) au lieu de la réponse complète. */
    bandsOnly?: boolean;
    showBass?: boolean;
    /** Réponse mesurée au micro, tracée en gris derrière la correction (calibration). */
    measured?: CurvePoint[];
    selectedIdx?: number;
    onSelect?: (idx: number) => void;
    tone?: "gold" | "ice";
    height?: number;
}

const W = 360;
const PAD_X = 6;
const F_LABELS: [number, string][] = [
    [50, "50"],
    [200, "200"],
    [1000, "1k"],
    [5000, "5k"],
    [15000, "15k"],
];

/** Courbe de réponse épurée : ligne, aplat léger, poche "confort", nœuds de bandes. */
export function CurveChart({
    params,
    eqMode = "simple",
    bands,
    bandsOnly,
    showBass,
    measured,
    selectedIdx,
    onSelect,
    tone = "gold",
    height = 150,
}: Props) {
    const H = height;
    const PAD_T = 12;
    const PAD_B = 22;
    const plotH = H - PAD_T - PAD_B;
    const RANGE = bandsOnly ? 18 : 15;

    const x = (f: number) => PAD_X + ((Math.log10(f) - Math.log10(20)) / 3) * (W - 2 * PAD_X);
    const y = (db: number) => PAD_T + ((RANGE - Math.max(-RANGE, Math.min(RANGE, db))) / (2 * RANGE)) * plotH;
    const line = (pts: CurvePoint[]) => "M" + pts.map((p) => `${x(p.f).toFixed(1)},${y(p.db).toFixed(1)}`).join("L");
    const area = (pts: CurvePoint[]) => `${line(pts)}L${x(20000)},${y(0)}L${x(20)},${y(0)}Z`;

    const comfortOn = params.comfort >= 0.5;
    const bypass = params.bypass >= 0.5;

    const paths = useMemo(() => {
        if (bandsOnly) {
            const pts = computeBandsOnlyCurve(bands ?? [], 140);
            return { main: line(pts), fill: area(pts), pocket: "", bass: "", measured: measured ? line(measured) : "" };
        }
        const c = computeResponseCurves(params, 140, eqMode, bands);
        const main = comfortOn ? c.withComfortPts : c.noComfortPts;
        const upper = c.noComfortPts.map((p) => `${x(p.f).toFixed(1)},${y(p.db).toFixed(1)}`);
        const lower = [...c.withComfortPts].reverse().map((p) => `${x(p.f).toFixed(1)},${y(p.db).toFixed(1)}`);
        return {
            main: line(main),
            fill: area(main),
            pocket: comfortOn ? `M${upper.join("L")}L${lower.join("L")}Z` : "",
            bass: showBass ? line(c.withDynBassPts) : "",
            measured: "",
        };
    }, [params, eqMode, bands, bandsOnly, comfortOn, showBass, measured, H]);

    const nodes = (bandsOnly || eqMode === "peq15") && bands ? bands : null;

    return (
        <div class={`curve tone-${tone} ${bypass && !bandsOnly ? "is-bypass" : ""}`}>
            <svg viewBox={`0 0 ${W} ${H}`} class="curve-svg" aria-label="Courbe de réponse">
                <defs>
                    <linearGradient id={`fill-${tone}`} x1="0" x2="0" y1="0" y2="1">
                        <stop offset="0%" stop-color="currentColor" stop-opacity="0.22" />
                        <stop offset="100%" stop-color="currentColor" stop-opacity="0" />
                    </linearGradient>
                </defs>
                {[-12, -6, 6, 12].map((db) => (
                    <line key={db} x1={0} x2={W} y1={y(db)} y2={y(db)} class="curve-grid" />
                ))}
                <line x1={0} x2={W} y1={y(0)} y2={y(0)} class="curve-zero" />
                {F_LABELS.map(([f, l]) => (
                    <text key={f} x={x(f)} y={H - 6} class="curve-label" text-anchor="middle">
                        {l}
                    </text>
                ))}
                {bypass && !bandsOnly ? (
                    <line x1={0} x2={W} y1={y(0)} y2={y(0)} class="curve-line" />
                ) : (
                    <>
                        {paths.measured && <path d={paths.measured} class="curve-measured" />}
                        {paths.bass && <path d={paths.bass} class="curve-bass" />}
                        <path d={paths.fill} fill={`url(#fill-${tone})`} class="curve-fill" />
                        {paths.pocket && <path d={paths.pocket} class="curve-pocket" />}
                        <path d={paths.main} class="curve-line" />
                    </>
                )}
                {nodes &&
                    nodes.map((b, i) => (
                        <g
                            key={b.id}
                            class={`curve-node ${i === selectedIdx ? "sel" : ""} ${b.enabled ? "" : "off"}`}
                            onClick={() => onSelect?.(i)}
                        >
                            <circle cx={x(b.freq)} cy={y(b.enabled ? b.gain : 0)} r={14} class="hit" />
                            <circle cx={x(b.freq)} cy={y(b.enabled ? b.gain : 0)} r={i === selectedIdx ? 5.5 : 3.5} />
                        </g>
                    ))}
            </svg>
            {bypass && !bandsOnly && <span class="curve-badge">Son d'origine</span>}
            {paths.measured && (
                <div class="curve-legend">
                    <span class="lg-measured">Mesure</span>
                    <span class="lg-eq">Correction</span>
                </div>
            )}
            {paths.bass && !bypass && (
                <div class="curve-legend">
                    <span class="lg-eq">Égaliseur</span>
                    {comfortOn && <span class="lg-comfort">Confort</span>}
                    <span class="lg-bass">Graves dynamiques (maximum)</span>
                </div>
            )}
        </div>
    );
}
