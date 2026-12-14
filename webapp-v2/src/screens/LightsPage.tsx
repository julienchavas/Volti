import { useState } from "preact/hooks";
import {
    DMX_MAX_FIXTURES,
    DMX_MH_MODES,
    DMX_PROFILES,
    DMX_ROLES,
    DmxFixture,
    EMPTY_FIXTURE,
    LED_MODES,
    LIGHT_SWATCHES,
    LedModeId,
    LedState,
    fixtureChannels,
    fixtureOverlaps,
    nextFreeAddress,
} from "../lights/lights";
import type { Volti } from "../state/useVolti";
import { Icon } from "../ui/icons";
import { PageHeader, Panel, Picker, Row, Section, Sheet, Slider, Switch, ToggleRow, haptic } from "../ui/kit";

// ---------------------------------------------------------------------------
// Aperçu animé du bandeau
// ---------------------------------------------------------------------------

/** Couleur d'aperçu du mode Témoin (même code couleur que le firmware). */
const STATUS_COLOR = "#E2B857";

function LedStrip({ led }: { led: LedState }) {
    const off = led.mode === "off";
    const color = led.mode === "status" ? STATUS_COLOR : led.color;
    const speed = 2.6 - (led.speed / 100) * 2;
    return (
        <div
            class={`led-strip mode-${led.mode}`}
            aria-hidden="true"
            style={{
                "--led": color,
                "--bri": off ? 0 : 0.25 + (led.bri / 100) * 0.75,
                "--spd": `${speed.toFixed(2)}s`,
            } as Record<string, string | number>}
        >
            {Array.from({ length: 24 }, (_, i) => (
                <i key={i} style={{ "--i": i } as Record<string, number>} />
            ))}
        </div>
    );
}

function Swatches({ value, disabled, onChange }: { value: string; disabled?: boolean; onChange: (c: string) => void }) {
    const custom = !LIGHT_SWATCHES.includes(value.toUpperCase());
    return (
        <div class="swatch-row" role="radiogroup" aria-label="Couleur">
            {LIGHT_SWATCHES.map((c) => (
                <button
                    key={c}
                    role="radio"
                    aria-checked={c === value}
                    aria-label={c}
                    class={`swatch ${c === value ? "on" : ""}`}
                    style={{ "--c": c } as Record<string, string>}
                    disabled={disabled}
                    onClick={() => {
                        haptic();
                        onChange(c);
                    }}
                />
            ))}
            <label class={`swatch custom ${custom ? "on" : ""}`} style={{ "--c": custom ? value : "transparent" } as Record<string, string>}>
                <Icon name="plus" size={16} />
                <input
                    type="color"
                    value={value.toLowerCase()}
                    disabled={disabled}
                    aria-label="Couleur personnalisée"
                    onInput={(e) => onChange((e.target as HTMLInputElement).value.toUpperCase())}
                />
            </label>
        </div>
    );
}

// ---------------------------------------------------------------------------
// Page Lumières
// ---------------------------------------------------------------------------

export function LightsPage({ v, onBack, onFixtures }: { v: Volti; onBack: () => void; onFixtures: () => void }) {
    const { led, dmx, interactive } = v;
    const ledOn = led.mode !== "off";
    const mode = LED_MODES.find((m) => m.id === led.mode);
    const fixtures = dmx.fixtures.filter((f) => f.addr > 0);
    const hasMoving = fixtures.some((f) => DMX_PROFILES[f.prof]?.moving);
    const [held, setHeld] = useState(false);

    const unsupported = v.lightsChecked && !v.ledAvailable && !v.dmxAvailable;

    return (
        <main class="screen">
            <PageHeader title="Lumières" onBack={onBack} sub="Bandeau LED et projecteurs DMX synchronisés avec la musique" />

            <LedStrip led={v.ledAvailable ? led : { ...led, mode: "off" }} />

            {unsupported && (
                <p class="soon-banner">
                    <span class="soon-tag">Firmware</span>
                    Mettez à jour l'enceinte pour piloter l'éclairage.
                </p>
            )}

            {v.ledAvailable && (
                <Section title="Bandeau LED" action={<span class="title-aside">{led.count} LED</span>}>
                    <Panel class="list">
                        <ToggleRow
                            icon="light"
                            title="Bandeau"
                            sub={ledOn ? `Allumé · ${led.bri} %` : "Éteint"}
                            checked={ledOn}
                            disabled={!interactive}
                            onChange={v.setLedOn}
                        />
                    </Panel>

                    {ledOn && (
                        <>
                            <Picker<LedModeId>
                                title="Animation"
                                value={led.mode}
                                disabled={!interactive}
                                options={LED_MODES.map((m) => ({ value: m.id, label: m.label, desc: m.desc }))}
                                onChange={(m) => v.setLed({ mode: m })}
                            />
                            <Panel class="pad">
                                <Slider
                                    label="Luminosité"
                                    min={0}
                                    max={100}
                                    step={1}
                                    def={30}
                                    unit="%"
                                    value={led.bri}
                                    disabled={!interactive}
                                    onChange={(x) => v.setLed({ bri: x })}
                                />
                                {mode?.color && <Swatches value={led.color} disabled={!interactive} onChange={(c) => v.setLed({ color: c })} />}
                                {mode?.speed && (
                                    <Slider
                                        label="Vitesse"
                                        min={0}
                                        max={100}
                                        step={1}
                                        def={50}
                                        unit="%"
                                        value={led.speed}
                                        disabled={!interactive}
                                        onChange={(x) => v.setLed({ speed: x })}
                                    />
                                )}
                                {mode?.sens && (
                                    <Slider
                                        label="Sensibilité à la musique"
                                        min={0}
                                        max={100}
                                        step={1}
                                        def={60}
                                        unit="%"
                                        value={led.sens}
                                        disabled={!interactive}
                                        onChange={(x) => v.setLed({ sens: x })}
                                    />
                                )}
                            </Panel>
                        </>
                    )}

                    <Panel class="list">
                        <ToggleRow
                            icon="bell"
                            title="Signaler les changements"
                            sub="Bref flash au changement de source ou à la coupure du son"
                            checked={led.status}
                            disabled={!interactive}
                            onChange={(on) => v.setLed({ status: on })}
                        />
                    </Panel>

                    {v.expert && (
                        <Panel class="pad">
                            <Slider
                                label="Nombre de LED"
                                code="led count"
                                hint="Longueur réelle du bandeau branché"
                                min={1}
                                max={led.max}
                                step={1}
                                def={24}
                                accent="ice"
                                value={led.count}
                                disabled={!interactive}
                                onChange={(x) => v.setLed({ count: x })}
                            />
                            <div class="panel-foot">
                                <span class="hint">Réglages du bandeau</span>
                                <button
                                    class="text-btn"
                                    disabled={!interactive}
                                    onClick={() => window.confirm("Réinitialiser le bandeau LED ?") && v.resetLights("led")}
                                >
                                    <Icon name="reset" size={16} /> Réinitialiser
                                </button>
                            </div>
                        </Panel>
                    )}
                </Section>
            )}

            {v.dmxAvailable && (
                <Section title="Projecteurs" action={<span class="title-aside">DMX512</span>}>
                    <Panel class="list">
                        <ToggleRow
                            icon="spot"
                            title="Sortie DMX"
                            sub={fixtures.length ? `${fixtures.length} projecteur${fixtures.length > 1 ? "s" : ""} configuré${fixtures.length > 1 ? "s" : ""}` : "Aucun projecteur configuré"}
                            checked={dmx.enabled}
                            disabled={!interactive}
                            onChange={(on) => v.setDmx({ enabled: on })}
                        />
                        <Row
                            icon="speakers"
                            title="Mes projecteurs"
                            sub="Adresses, types et rôle musical"
                            value={`${fixtures.length} / ${DMX_MAX_FIXTURES}`}
                            chevron
                            onClick={onFixtures}
                        />
                    </Panel>

                    {dmx.enabled && (
                        <>
                            <div class="dmx-actions">
                                <button
                                    class={`dmx-btn flash ${held ? "held" : ""}`}
                                    disabled={!interactive || dmx.blackout}
                                    onPointerDown={(e) => {
                                        (e.currentTarget as HTMLElement).setPointerCapture(e.pointerId);
                                        haptic(12);
                                        setHeld(true);
                                        v.dmxFlash(true);
                                    }}
                                    onPointerUp={() => {
                                        if (!held) return;
                                        setHeld(false);
                                        v.dmxFlash(false);
                                    }}
                                    onPointerCancel={() => {
                                        if (!held) return;
                                        setHeld(false);
                                        v.dmxFlash(false);
                                    }}
                                    onContextMenu={(e) => e.preventDefault()}
                                >
                                    <Icon name="flash" size={22} />
                                    <strong>Flash</strong>
                                    <small>Maintenir</small>
                                </button>
                                <button
                                    class={`dmx-btn blackout ${dmx.blackout ? "on" : ""}`}
                                    disabled={!interactive}
                                    aria-pressed={dmx.blackout}
                                    onClick={() => {
                                        haptic(12);
                                        v.setDmx({ blackout: !dmx.blackout });
                                    }}
                                >
                                    <Icon name="power" size={22} />
                                    <strong>Blackout</strong>
                                    <small>{dmx.blackout ? "Actif" : "Tout éteindre"}</small>
                                </button>
                            </div>

                            <Panel class="list">
                                <ToggleRow
                                    icon="light"
                                    title="Suivre le bandeau"
                                    sub="Même couleur et même animation que le bandeau LED"
                                    checked={dmx.sync}
                                    disabled={!interactive}
                                    onChange={(on) => v.setDmx({ sync: on })}
                                />
                                <ToggleRow
                                    icon="flash"
                                    title="Stroboscope sur les temps forts"
                                    sub="Éclair bref à chaque coup de grosse caisse"
                                    checked={dmx.astrobe}
                                    disabled={!interactive}
                                    onChange={(on) => v.setDmx({ astrobe: on })}
                                />
                            </Panel>

                            <Panel class="pad">
                                <Slider
                                    label="Intensité générale"
                                    min={0}
                                    max={100}
                                    step={1}
                                    def={80}
                                    unit="%"
                                    value={dmx.bri}
                                    disabled={!interactive}
                                    onChange={(x) => v.setDmx({ bri: x })}
                                />
                                {!dmx.sync && <Swatches value={dmx.color} disabled={!interactive} onChange={(c) => v.setDmx({ color: c })} />}
                                <Slider
                                    label="Stroboscope"
                                    hint="0 = désactivé"
                                    min={0}
                                    max={100}
                                    step={1}
                                    def={0}
                                    format={(x) => (x === 0 ? "Off" : String(x))}
                                    unit={dmx.strobe === 0 ? "" : "%"}
                                    value={dmx.strobe}
                                    disabled={!interactive}
                                    onChange={(x) => v.setDmx({ strobe: x })}
                                />
                            </Panel>

                            {hasMoving && (
                                <Section title="Lyres">
                                    <Picker<string>
                                        title="Mouvement"
                                        value={DMX_MH_MODES[dmx.mhMode]?.id ?? null}
                                        disabled={!interactive}
                                        options={DMX_MH_MODES.map((m) => ({ value: m.id, label: m.label }))}
                                        onChange={(id) => v.setDmx({ mhMode: DMX_MH_MODES.findIndex((m) => m.id === id) })}
                                    />
                                    <Panel class="pad">
                                        {dmx.mhMode === 0 ? (
                                            <>
                                                <Slider
                                                    label="Panoramique"
                                                    min={0}
                                                    max={255}
                                                    step={1}
                                                    def={128}
                                                    value={dmx.pan}
                                                    disabled={!interactive}
                                                    onChange={(x) => v.setDmx({ pan: x })}
                                                />
                                                <Slider
                                                    label="Inclinaison"
                                                    min={0}
                                                    max={255}
                                                    step={1}
                                                    def={128}
                                                    value={dmx.tilt}
                                                    disabled={!interactive}
                                                    onChange={(x) => v.setDmx({ tilt: x })}
                                                />
                                            </>
                                        ) : (
                                            <>
                                                <Slider
                                                    label="Vitesse"
                                                    min={0}
                                                    max={100}
                                                    step={1}
                                                    def={45}
                                                    unit="%"
                                                    value={dmx.mhSpeed}
                                                    disabled={!interactive}
                                                    onChange={(x) => v.setDmx({ mhSpeed: x })}
                                                />
                                                <Slider
                                                    label="Amplitude"
                                                    min={0}
                                                    max={100}
                                                    step={1}
                                                    def={50}
                                                    unit="%"
                                                    value={dmx.mhRange}
                                                    disabled={!interactive}
                                                    onChange={(x) => v.setDmx({ mhRange: x })}
                                                />
                                            </>
                                        )}
                                    </Panel>
                                </Section>
                            )}
                        </>
                    )}
                </Section>
            )}
        </main>
    );
}

// ---------------------------------------------------------------------------
// Projecteurs DMX : liste, plan d'adressage, édition
// ---------------------------------------------------------------------------

const FIX_HUES = ["#E2B857", "#38BDF8", "#10B981", "#A855F7", "#FF7A1A", "#EC4899"];

function UniverseMap({ fixtures }: { fixtures: DmxFixture[] }) {
    const used = fixtures
        .map((f, i) => ({ f, i }))
        .filter(({ f }) => f.addr > 0);
    const end = used.reduce((m, { f }) => Math.max(m, f.addr + fixtureChannels(f) - 1), 0);
    const span = Math.max(48, Math.ceil(end / 16) * 16);
    return (
        <div class="dmx-map">
            <div class="dmx-map-bar">
                {used.map(({ f, i }) => (
                    <span
                        key={i}
                        class={`${fixtureOverlaps(fixtures, i).length ? "clash" : ""} ${f.en ? "" : "off"}`}
                        style={{
                            left: `${((f.addr - 1) / span) * 100}%`,
                            width: `${(fixtureChannels(f) / span) * 100}%`,
                            "--c": FIX_HUES[i % FIX_HUES.length],
                        } as Record<string, string>}
                    >
                        {i + 1}
                    </span>
                ))}
            </div>
            <div class="dmx-map-scale">
                <span>1</span>
                <span>{end ? `canaux utilisés : 1–${end}` : "univers vide"}</span>
                <span>{span}</span>
            </div>
        </div>
    );
}

function FixtureSheet({
    slot,
    initial,
    fixtures,
    disabled,
    onSave,
    onDelete,
    onClose,
}: {
    slot: number;
    initial: DmxFixture;
    fixtures: DmxFixture[];
    disabled: boolean;
    onSave: (f: DmxFixture) => void;
    onDelete: () => void;
    onClose: () => void;
}) {
    const [f, setF] = useState<DmxFixture>(initial);
    const isNew = fixtures[slot].addr === 0;
    const prof = DMX_PROFILES[f.prof];
    const lastCh = f.addr + fixtureChannels(f) - 1;
    const preview = fixtures.map((x, i) => (i === slot ? f : x));
    const clashes = fixtureOverlaps(preview, slot);
    const valid = f.addr >= 1 && lastCh <= 512;

    return (
        <Sheet title={isNew ? `Nouveau projecteur ${slot + 1}` : `Projecteur ${slot + 1}`} onClose={onClose}>
            {(close) => (
                <div class="fixture-form">
                    <div class="field">
                        <span>Adresse DMX</span>
                        <div class="stepper">
                            <button class="round-btn" disabled={f.addr <= 1} onClick={() => setF({ ...f, addr: f.addr - 1 })} aria-label="Adresse −1">
                                <Icon name="minus" size={18} />
                            </button>
                            <input
                                type="number"
                                inputMode="numeric"
                                min={1}
                                max={512}
                                value={f.addr}
                                onInput={(e) => {
                                    const n = parseInt((e.target as HTMLInputElement).value, 10);
                                    if (Number.isFinite(n)) setF({ ...f, addr: Math.max(1, Math.min(512, n)) });
                                }}
                            />
                            <button class="round-btn" disabled={lastCh >= 512} onClick={() => setF({ ...f, addr: f.addr + 1 })} aria-label="Adresse +1">
                                <Icon name="plus" size={18} />
                            </button>
                        </div>
                        <small class={`fixture-range ${clashes.length || !valid ? "warn" : ""}`}>
                            {!valid
                                ? "Dépasse le canal 512"
                                : clashes.length
                                  ? `Canaux ${f.addr}–${lastCh} : chevauche le projecteur ${clashes.map((c) => c + 1).join(", ")}`
                                  : `Occupe les canaux ${f.addr}–${lastCh}`}
                        </small>
                    </div>

                    <label class="field">
                        <span>Type</span>
                        <select value={f.prof} onChange={(e) => setF({ ...f, prof: Number((e.target as HTMLSelectElement).value) })}>
                            {DMX_PROFILES.map((p, i) => (
                                <option key={p.id} value={i}>
                                    {p.label} · {p.channels} canal{p.channels > 1 ? "aux" : ""}
                                </option>
                            ))}
                        </select>
                        <small class="fixture-range">{prof?.detail}</small>
                    </label>

                    <label class="field">
                        <span>Réagit à</span>
                        <select value={f.role} onChange={(e) => setF({ ...f, role: Number((e.target as HTMLSelectElement).value) })}>
                            {DMX_ROLES.map((r, i) => (
                                <option key={r.id} value={i}>
                                    {r.label}
                                </option>
                            ))}
                        </select>
                        <small class="fixture-range">{DMX_ROLES[f.role]?.desc}</small>
                    </label>

                    <Slider label="Intensité maximale" min={0} max={100} step={1} def={100} unit="%" value={f.bri} onChange={(x) => setF({ ...f, bri: x })} />

                    <label class="row fixture-toggle">
                        <span class="row-text">
                            <span class="row-title">Actif</span>
                            <span class="row-sub">Décocher pour l'exclure sans perdre sa configuration</span>
                        </span>
                        <Switch checked={f.en} onChange={(on) => setF({ ...f, en: on })} />
                    </label>

                    <button
                        class="primary-btn"
                        disabled={disabled || !valid}
                        onClick={() => {
                            onSave(f);
                            close();
                        }}
                    >
                        {isNew ? "Ajouter" : "Enregistrer"}
                    </button>
                    {!isNew && (
                        <button
                            class="text-btn danger"
                            disabled={disabled}
                            onClick={() => {
                                onDelete();
                                close();
                            }}
                        >
                            <Icon name="trash" size={16} /> Retirer ce projecteur
                        </button>
                    )}
                </div>
            )}
        </Sheet>
    );
}

export function FixturesPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const { dmx, interactive } = v;
    const [edit, setEdit] = useState<number | null>(null);
    const [testCh, setTestCh] = useState(1);
    const [testVal, setTestVal] = useState(0);
    const freeSlot = dmx.fixtures.findIndex((f) => f.addr === 0);
    const used = dmx.fixtures.map((f, i) => ({ f, i })).filter(({ f }) => f.addr > 0);

    return (
        <main class="screen">
            <PageHeader title="Mes projecteurs" onBack={onBack} sub="Jusqu'à 12 projecteurs sur un univers DMX512" />

            <Panel class="pad">
                <UniverseMap fixtures={dmx.fixtures} />
            </Panel>

            <Panel class="list">
                {used.length === 0 && (
                    <p class="empty-note">
                        Branchez vos projecteurs en chaîne sur la sortie DMX, réglez leur adresse sur l'appareil, puis ajoutez-les
                        ici.
                    </p>
                )}
                {used.map(({ f, i }) => {
                    const p = DMX_PROFILES[f.prof];
                    const clash = fixtureOverlaps(dmx.fixtures, i).length > 0;
                    return (
                        <Row
                            key={i}
                            icon="spot"
                            title={`Projecteur ${i + 1}`}
                            sub={`${p?.label ?? "?"} · ${DMX_ROLES[f.role]?.label ?? ""}${f.en ? "" : " · inactif"}`}
                            value={
                                <span class={`fixture-addr ${clash ? "warn" : ""}`} style={{ "--c": FIX_HUES[i % FIX_HUES.length] } as Record<string, string>}>
                                    {f.addr}–{f.addr + fixtureChannels(f) - 1}
                                </span>
                            }
                            chevron
                            onClick={() => setEdit(i)}
                        />
                    );
                })}
                <Row
                    icon="plus"
                    title="Ajouter un projecteur"
                    sub={freeSlot < 0 ? "Les 12 emplacements sont utilisés" : `Adresse suggérée : ${nextFreeAddress(dmx.fixtures)}`}
                    disabled={!interactive || freeSlot < 0}
                    onClick={() => setEdit(freeSlot)}
                />
            </Panel>

            {v.expert && (
                <Section title="Test de canal" action={<span class="ice-tag">Expert</span>}>
                    <Panel class="pad">
                        <Slider
                            label="Canal"
                            code="dmx ch"
                            min={1}
                            max={512}
                            step={1}
                            accent="ice"
                            value={testCh}
                            disabled={!interactive}
                            onChange={(x) => setTestCh(x)}
                        />
                        <Slider
                            label="Valeur forcée"
                            min={0}
                            max={255}
                            step={1}
                            accent="ice"
                            value={testVal}
                            disabled={!interactive}
                            onChange={(x) => {
                                setTestVal(x);
                                v.dmxChannel(testCh, x);
                            }}
                        />
                        <div class="panel-foot">
                            <span class="hint">Force un canal brut pour identifier un appareil</span>
                            <button
                                class="text-btn"
                                disabled={!interactive}
                                onClick={() => {
                                    setTestVal(0);
                                    v.dmxChannel(0, null);
                                }}
                            >
                                <Icon name="reset" size={16} /> Libérer
                            </button>
                        </div>
                    </Panel>
                    <Panel class="list">
                        <Row
                            icon="reset"
                            title="Réinitialiser le DMX"
                            sub="Efface les projecteurs et les réglages"
                            tone="danger"
                            disabled={!interactive}
                            onClick={() => window.confirm("Effacer tous les projecteurs et réglages DMX ?") && v.resetLights("dmx")}
                        />
                    </Panel>
                </Section>
            )}

            {edit !== null && edit >= 0 && (
                <FixtureSheet
                    key={edit}
                    slot={edit}
                    initial={dmx.fixtures[edit].addr ? dmx.fixtures[edit] : { ...EMPTY_FIXTURE, addr: nextFreeAddress(dmx.fixtures) }}
                    fixtures={dmx.fixtures}
                    disabled={!interactive}
                    onSave={(f) => v.setFixture(edit, f)}
                    onDelete={() => v.setFixture(edit, { ...EMPTY_FIXTURE, addr: 0 })}
                    onClose={() => setEdit(null)}
                />
            )}
        </main>
    );
}
