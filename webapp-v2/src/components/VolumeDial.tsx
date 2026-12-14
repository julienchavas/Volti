import { useRef, useState } from "preact/hooks";
import { Icon } from "../ui/icons";
import { haptic } from "../ui/kit";

interface Props {
    value: number; // 0..100
    disabled?: boolean;
    caption: string;
    onChange: (v: number) => void;
}

const SWEEP = 270; // degrés
const START = 135; // angle de départ (bas gauche), sens horaire
const R = 92;
const C = 2 * Math.PI * R;
const TICKS = 41;

/** Graduations et rail de la molette (aussi utilisés par l'écran de connexion). */
export function DialScale({ value }: { value: number }) {
    return (
        <>
            {Array.from({ length: TICKS }, (_, i) => {
                const a = ((START + (i / (TICKS - 1)) * SWEEP) * Math.PI) / 180;
                const lit = i / (TICKS - 1) <= value / 100;
                const r1 = 106;
                const r2 = i % 10 === 0 ? 100 : 102.5;
                return (
                    <line
                        key={i}
                        x1={110 + r1 * Math.cos(a)}
                        y1={110 + r1 * Math.sin(a)}
                        x2={110 + r2 * Math.cos(a)}
                        y2={110 + r2 * Math.sin(a)}
                        class={`dial-tick ${lit ? "lit" : ""}`}
                        style={{ "--i": i }}
                    />
                );
            })}
            <circle
                cx={110}
                cy={110}
                r={R}
                class="dial-rail"
                stroke-dasharray={`${(SWEEP / 360) * C} ${C}`}
                transform={`rotate(${START} 110 110)`}
            />
        </>
    );
}

/** Molette de volume circulaire (glisser sur l'anneau, ou boutons − / +). */
export function VolumeDial({ value, disabled, caption, onChange }: Props) {
    const svgRef = useRef<SVGSVGElement>(null);
    const [dragging, setDragging] = useState(false);
    const lastEmit = useRef(value);

    const arcLen = (SWEEP / 360) * C;
    const progress = (Math.max(0, Math.min(100, value)) / 100) * arcLen;

    const valueFromPointer = (clientX: number, clientY: number): number | null => {
        const svg = svgRef.current;
        if (!svg) return null;
        const r = svg.getBoundingClientRect();
        const dx = clientX - (r.left + r.width / 2);
        const dy = clientY - (r.top + r.height / 2);
        const deg = (Math.atan2(dy, dx) * 180) / Math.PI;
        let rel = (deg - START + 720) % 360;
        if (rel > SWEEP) rel = rel > SWEEP + (360 - SWEEP) / 2 ? 0 : SWEEP;
        return Math.round((rel / SWEEP) * 100);
    };

    const handle = (clientX: number, clientY: number, first: boolean) => {
        const v = valueFromPointer(clientX, clientY);
        if (v === null) return;
        // Pas de saut 0 ↔ 100 en traversant la zone morte du bas
        if (!first && Math.abs(v - lastEmit.current) > 40) return;
        if (v !== lastEmit.current) {
            if (v === 0 || v === 100) haptic(12);
            lastEmit.current = v;
            onChange(v);
        }
    };

    const step = (d: number) => {
        const v = Math.max(0, Math.min(100, value + d));
        lastEmit.current = v;
        onChange(v);
    };

    // Angle du curseur
    const knobDeg = START + (value / 100) * SWEEP;
    const kx = 110 + R * Math.cos((knobDeg * Math.PI) / 180);
    const ky = 110 + R * Math.sin((knobDeg * Math.PI) / 180);

    return (
        <div class={`dial ${disabled ? "is-disabled" : ""} ${dragging ? "dragging" : ""}`}>
            <svg
                ref={svgRef}
                viewBox="0 0 220 220"
                class="dial-svg"
                role="slider"
                aria-label="Volume"
                aria-valuemin={0}
                aria-valuemax={100}
                aria-valuenow={value}
                tabIndex={disabled ? -1 : 0}
                onKeyDown={(e) => {
                    if (disabled) return;
                    if (e.key === "ArrowUp" || e.key === "ArrowRight") step(2);
                    if (e.key === "ArrowDown" || e.key === "ArrowLeft") step(-2);
                }}
                onPointerDown={(e) => {
                    if (disabled) return;
                    (e.currentTarget as Element).setPointerCapture(e.pointerId);
                    lastEmit.current = value;
                    setDragging(true);
                    handle(e.clientX, e.clientY, true);
                }}
                onPointerMove={(e) => dragging && handle(e.clientX, e.clientY, false)}
                onPointerUp={() => setDragging(false)}
                onPointerCancel={() => setDragging(false)}
            >
                <DialScale value={value} />
                <circle
                    cx={110}
                    cy={110}
                    r={R}
                    class="dial-progress"
                    stroke-dasharray={`${progress} ${C}`}
                    transform={`rotate(${START} 110 110)`}
                />
                <circle cx={kx} cy={ky} r={7} class="dial-knob" />
            </svg>
            <div class="dial-center">
                <span class="dial-value">{Math.round(value)}</span>
                <span class="dial-caption">{caption}</span>
            </div>
            <div class="dial-steps">
                <button class="round-btn" disabled={disabled} onClick={() => step(-5)} aria-label="Moins fort">
                    <Icon name="minus" />
                </button>
                <button class="round-btn" disabled={disabled} onClick={() => step(5)} aria-label="Plus fort">
                    <Icon name="plus" />
                </button>
            </div>
        </div>
    );
}
