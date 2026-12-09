import { useState } from "preact/hooks";

interface Props {
    label: string;
    code?: string;
    hint?: string;
    min: number;
    max: number;
    step: number;
    value: number;
    defaultValue?: number;
    unit: string;
    accent?: "gold" | "emerald" | "ice";
    disabled?: boolean;
    onChange: (val: number) => void;
}

export function ParamSlider({
    label,
    code,
    hint,
    min,
    max,
    step,
    value,
    defaultValue,
    unit,
    accent = "gold",
    disabled,
    onChange,
}: Props) {
    const [dragging, setDragging] = useState(false);
    const [localVal, setLocalVal] = useState(value);

    const displayed = Number((dragging ? localVal : value).toFixed(2));
    const pct = Math.max(0, Math.min(100, ((displayed - min) / Math.max(1e-9, max - min)) * 100));

    return (
        <div class={`param accent-${accent}`}>
            <div class="param-head">
                <div class="param-title-wrap">
                    <span class="param-label">{label}</span>
                    {code && <span class="param-code">{code}</span>}
                </div>
                <span class="param-val">
                    {displayed} {unit}
                </span>
            </div>
            {hint && <p class="param-hint">{hint}</p>}
            <div class="slider-track-wrap">
                <input
                    type="range"
                    min={min}
                    max={max}
                    step={step}
                    value={displayed}
                    disabled={disabled}
                    style={{ "--pct": `${pct}%` } as Record<string, string>}
                    onPointerDown={() => {
                        setDragging(true);
                        setLocalVal(value);
                    }}
                    onPointerUp={() => setDragging(false)}
                    onPointerCancel={() => setDragging(false)}
                    onDblClick={() => {
                        if (!disabled && defaultValue !== undefined) {
                            setLocalVal(defaultValue);
                            onChange(defaultValue);
                        }
                    }}
                    onInput={(e) => {
                        const next = parseFloat((e.target as HTMLInputElement).value);
                        setLocalVal(next);
                        onChange(next);
                    }}
                />
            </div>
        </div>
    );
}