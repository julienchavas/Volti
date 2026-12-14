import { ComponentChildren } from "preact";
import { useEffect, useRef, useState } from "preact/hooks";
import { FUTURE, FutureId } from "../sound/catalog";
import { Icon, IconName } from "./icons";

export type Accent = "gold" | "emerald" | "ice" | "danger";

/** Petite vibration (Android) : passage à 0 dB, appui long… */
export function haptic(ms = 8): void {
    try {
        navigator.vibrate?.(ms);
    } catch {
        /* non supporté */
    }
}

/** Nombre à la française : virgule décimale, vrai signe moins, jamais « −0 ». */
const fmt = (v: number, step: number) => {
    const decimals = step >= 1 ? 0 : step >= 0.1 ? 1 : 2;
    const s = v.toFixed(decimals);
    return (Number(s) === 0 ? s.replace("-", "") : s).replace(".", ",").replace("-", "−");
};

// ---------------------------------------------------------------------------
// Structure
// ---------------------------------------------------------------------------

export function Section({
    title,
    action,
    children,
    flush,
}: {
    title?: string;
    action?: ComponentChildren;
    children: ComponentChildren;
    flush?: boolean;
}) {
    return (
        <section class={`section ${flush ? "flush" : ""}`}>
            {(title || action) && (
                <header class="section-head">
                    {title && <h2>{title}</h2>}
                    {action}
                </header>
            )}
            {children}
        </section>
    );
}

export function Panel({ children, class: cls }: { children: ComponentChildren; class?: string }) {
    return <div class={`panel ${cls ?? ""}`}>{children}</div>;
}

export function PageHeader({ title, onBack, sub }: { title: string; onBack: () => void; sub?: string }) {
    return (
        <header class="page-head">
            <button class="icon-btn" onClick={onBack} aria-label="Retour">
                <Icon name="chevronLeft" />
            </button>
            <div>
                <h1>{title}</h1>
                {sub && <p>{sub}</p>}
            </div>
        </header>
    );
}

// ---------------------------------------------------------------------------
// Lignes de liste (style réglages)
// ---------------------------------------------------------------------------

interface RowProps {
    icon?: IconName;
    title: string;
    sub?: string;
    value?: ComponentChildren;
    onClick?: () => void;
    chevron?: boolean;
    disabled?: boolean;
    tone?: Accent;
}

export function Row({ icon, title, sub, value, onClick, chevron, disabled, tone }: RowProps) {
    const Tag = onClick ? "button" : "div";
    return (
        <Tag class={`row ${tone ? `tone-${tone}` : ""}`} onClick={onClick} disabled={disabled}>
            {icon && (
                <span class="row-icon">
                    <Icon name={icon} size={20} />
                </span>
            )}
            <span class="row-text">
                <span class="row-title">{title}</span>
                {sub && <span class="row-sub">{sub}</span>}
            </span>
            {value !== undefined && <span class="row-value">{value}</span>}
            {chevron && <Icon name="chevronRight" size={18} class="row-chevron" />}
        </Tag>
    );
}

export function ToggleRow({
    icon,
    title,
    sub,
    checked,
    disabled,
    accent = "gold",
    onChange,
}: {
    icon?: IconName;
    title: string;
    sub?: string;
    checked: boolean;
    disabled?: boolean;
    accent?: Accent;
    onChange: (v: boolean) => void;
}) {
    return (
        <label class={`row ${disabled ? "is-disabled" : ""}`}>
            {icon && (
                <span class="row-icon">
                    <Icon name={icon} size={20} />
                </span>
            )}
            <span class="row-text">
                <span class="row-title">{title}</span>
                {sub && <span class="row-sub">{sub}</span>}
            </span>
            <Switch checked={checked} disabled={disabled} accent={accent} onChange={onChange} />
        </label>
    );
}

export function Switch({
    checked,
    disabled,
    accent = "gold",
    onChange,
}: {
    checked: boolean;
    disabled?: boolean;
    accent?: Accent;
    onChange: (v: boolean) => void;
}) {
    return (
        <span class={`switch accent-${accent}`}>
            <input
                type="checkbox"
                checked={checked}
                disabled={disabled}
                onChange={(e) => onChange((e.target as HTMLInputElement).checked)}
            />
            <span class="switch-track" />
        </span>
    );
}

/** Emplacement réservé à une fonction future (voir FUTURE dans catalog.ts). */
export function SoonRow({ id, icon }: { id: FutureId; icon?: IconName }) {
    const f = FUTURE[id];
    return (
        <div class="row is-soon">
            {icon && (
                <span class="row-icon">
                    <Icon name={icon} size={20} />
                </span>
            )}
            <span class="row-text">
                <span class="row-title">{f.title}</span>
                <span class="row-sub">{f.desc}</span>
            </span>
        </div>
    );
}

// ---------------------------------------------------------------------------
// Commandes
// ---------------------------------------------------------------------------

export function Segmented<T extends string | number>({
    options,
    value,
    onChange,
    disabled,
    label,
}: {
    options: { value: T; label: string; disabled?: boolean }[];
    value: T | null;
    onChange: (v: T) => void;
    disabled?: boolean;
    label: string;
}) {
    const idx = options.findIndex((o) => o.value === value);
    return (
        <div
            class="segmented"
            role="radiogroup"
            aria-label={label}
            style={{ "--n": options.length, "--i": Math.max(0, idx) } as Record<string, number>}
        >
            {idx >= 0 && <span class="segmented-thumb" />}
            {options.map((o) => (
                <button
                    key={String(o.value)}
                    role="radio"
                    aria-checked={o.value === value}
                    class={o.value === value ? "on" : ""}
                    disabled={disabled || o.disabled}
                    onClick={() => onChange(o.value)}
                >
                    {o.label}
                </button>
            ))}
        </div>
    );
}

interface SliderProps {
    label: string;
    min: number;
    max: number;
    step: number;
    value: number;
    unit?: string;
    def?: number;
    hint?: string;
    code?: string;
    accent?: Accent;
    disabled?: boolean;
    /** Vibre au passage par cette valeur (ex. 0 dB). */
    detent?: number;
    format?: (v: number) => string;
    onChange: (v: number) => void;
}

/** Curseur horizontal : valeur lisible, bouton de remise à zéro visible si modifié. */
export function Slider({
    label,
    min,
    max,
    step,
    value,
    unit = "",
    def,
    hint,
    code,
    accent = "gold",
    disabled,
    detent,
    format,
    onChange,
}: SliderProps) {
    const last = useRef(value);
    const pct = Math.max(0, Math.min(100, ((value - min) / Math.max(1e-9, max - min)) * 100));
    const zeroPct = detent !== undefined ? ((detent - min) / (max - min)) * 100 : null;
    const modified = def !== undefined && Math.abs(value - def) > step / 2;

    const emit = (v: number) => {
        if (detent !== undefined && (last.current - detent) * (v - detent) <= 0 && last.current !== v) haptic();
        last.current = v;
        onChange(v);
    };

    return (
        <div class={`slider accent-${accent} ${disabled ? "is-disabled" : ""}`}>
            <div class="slider-head">
                <span class="slider-label">
                    {label}
                    {code && <code>{code}</code>}
                </span>
                {def !== undefined && (
                    <button
                        class={`reset-btn ${modified ? "" : "hidden"}`}
                        disabled={disabled || !modified}
                        onClick={() => emit(def)}
                        aria-label={`Remettre ${label} à ${def}`}
                    >
                        <Icon name="reset" size={16} />
                    </button>
                )}
                <span class="slider-value">
                    {format ? format(value) : fmt(value, step)}
                    {unit && <small>{unit}</small>}
                </span>
            </div>
            {hint && <p class="slider-hint">{hint}</p>}
            <div class="slider-track">
                {zeroPct !== null && <span class="slider-detent" style={{ left: `${zeroPct}%` }} />}
                <input
                    type="range"
                    min={min}
                    max={max}
                    step={step}
                    value={value}
                    disabled={disabled}
                    style={{ "--pct": `${pct}%`, "--zero": `${zeroPct ?? 0}%` } as Record<string, string>}
                    class={zeroPct !== null ? "bipolar" : ""}
                    onInput={(e) => emit(parseFloat((e.target as HTMLInputElement).value))}
                />
            </div>
        </div>
    );
}

/** Fader vertical (EQ 3 bandes), centré sur 0 dB, double-tap = 0. */
export function Fader({
    label,
    sub,
    value,
    min,
    max,
    step,
    disabled,
    onChange,
}: {
    label: string;
    sub: string;
    value: number;
    min: number;
    max: number;
    step: number;
    disabled?: boolean;
    onChange: (v: number) => void;
}) {
    const trackRef = useRef<HTMLDivElement>(null);
    const [active, setActive] = useState(false);
    const last = useRef(value);
    const lastTap = useRef(0);

    const pctOf = (v: number) => ((v - min) / (max - min)) * 100;
    const pct = pctOf(value);
    const zero = pctOf(0);

    const emit = (v: number) => {
        const q = Math.max(min, Math.min(max, Math.round(v / step) * step));
        if (q === last.current) return;
        if ((last.current > 0 && q <= 0) || (last.current < 0 && q >= 0)) haptic(10);
        last.current = q;
        onChange(q);
    };

    const fromPointer = (clientY: number) => {
        const el = trackRef.current;
        if (!el) return;
        const r = el.getBoundingClientRect();
        const ratio = 1 - (clientY - r.top) / r.height;
        emit(min + Math.max(0, Math.min(1, ratio)) * (max - min));
    };

    return (
        <div class={`fader ${active ? "active" : ""} ${disabled ? "is-disabled" : ""}`}>
            <span class="fader-value">
                {value > 0 ? "+" : ""}
                {fmt(value, step)}
            </span>
            <div
                ref={trackRef}
                class="fader-track"
                role="slider"
                tabIndex={disabled ? -1 : 0}
                aria-label={label}
                aria-valuemin={min}
                aria-valuemax={max}
                aria-valuenow={value}
                onPointerDown={(e) => {
                    if (disabled) return;
                    const now = Date.now();
                    if (now - lastTap.current < 300) {
                        last.current = value;
                        emit(0);
                        lastTap.current = 0;
                        return;
                    }
                    lastTap.current = now;
                    (e.currentTarget as HTMLElement).setPointerCapture(e.pointerId);
                    last.current = value;
                    setActive(true);
                    fromPointer(e.clientY);
                }}
                onPointerMove={(e) => active && fromPointer(e.clientY)}
                onPointerUp={() => setActive(false)}
                onPointerCancel={() => setActive(false)}
                onKeyDown={(e) => {
                    if (disabled) return;
                    if (e.key === "ArrowUp") emit(value + step);
                    if (e.key === "ArrowDown") emit(value - step);
                }}
            >
                <span class="fader-zero" style={{ bottom: `${zero}%` }} />
                <span
                    class="fader-fill"
                    style={{ bottom: `${Math.min(pct, zero)}%`, height: `${Math.abs(pct - zero)}%` }}
                />
                <span class="fader-knob" style={{ bottom: `${pct}%` }} />
            </div>
            <span class="fader-label">{label}</span>
            <span class="fader-sub">{sub}</span>
        </div>
    );
}

// ---------------------------------------------------------------------------
// Sélecteur compact + feuille montante (bottom sheet)
// ---------------------------------------------------------------------------

export interface PickerOption<T> {
    value: T;
    label: string;
    desc?: string;
}

/** Feuille qui monte du bas de l'écran ; fermeture : fond, Échap, ou sélection. */
export function Sheet({
    title,
    onClose,
    children,
}: {
    title: string;
    onClose: () => void;
    /** Reçoit `close` pour fermer la feuille avec son animation. */
    children: (close: () => void) => ComponentChildren;
}) {
    const [closing, setClosing] = useState(false);
    const close = () => {
        if (closing) return;
        setClosing(true);
        window.setTimeout(onClose, 200);
    };

    useEffect(() => {
        const onKey = (e: KeyboardEvent) => e.key === "Escape" && close();
        window.addEventListener("keydown", onKey);
        document.body.style.overflow = "hidden";
        return () => {
            window.removeEventListener("keydown", onKey);
            document.body.style.overflow = "";
        };
    }, []);

    return (
        <div class={`sheet-layer ${closing ? "closing" : ""}`}>
            <div class="sheet-backdrop" onClick={close} />
            <div class="sheet" role="dialog" aria-modal="true" aria-label={title}>
                <span class="sheet-handle" />
                <h3 class="sheet-title">{title}</h3>
                <div class="sheet-body">{children(close)}</div>
            </div>
        </div>
    );
}

/**
 * Ligne qui n'affiche que le choix courant ; un appui ouvre une feuille
 * listant toutes les options (coche sur la sélection).
 */
export function Picker<T extends string>({
    title,
    value,
    current,
    options,
    disabled,
    onChange,
    footer,
}: {
    title: string;
    value: T | null;
    /** Libellé affiché quand aucune option ne correspond (ex. réglage personnalisé). */
    current?: { label: string; desc?: string };
    options: PickerOption<T>[];
    disabled?: boolean;
    onChange: (v: T) => void;
    footer?: (close: () => void) => ComponentChildren;
}) {
    const [open, setOpen] = useState(false);
    const sel = options.find((o) => o.value === value);
    const shown = sel ?? current ?? { label: "—" };

    return (
        <>
            <button class="picker" disabled={disabled} onClick={() => setOpen(true)} aria-haspopup="dialog">
                <span class="picker-text">
                    <strong>{shown.label}</strong>
                    {shown.desc && <small>{shown.desc}</small>}
                </span>
                <Icon name="chevronDown" size={18} />
            </button>
            {open && (
                <Sheet title={title} onClose={() => setOpen(false)}>
                    {(close) => (
                    <>
                    <div class="sheet-options" role="listbox">
                        {options.map((o) => (
                            <button
                                key={o.value}
                                role="option"
                                aria-selected={o.value === value}
                                class={`sheet-option ${o.value === value ? "on" : ""}`}
                                onClick={() => {
                                    if (o.value !== value) onChange(o.value);
                                    close();
                                }}
                            >
                                <span class="picker-text">
                                    <strong>{o.label}</strong>
                                    {o.desc && <small>{o.desc}</small>}
                                </span>
                                {o.value === value && <Icon name="check" size={20} />}
                            </button>
                        ))}
                    </div>
                    {footer && <div class="sheet-footer">{footer(close)}</div>}
                    </>
                    )}
                </Sheet>
            )}
        </>
    );
}
