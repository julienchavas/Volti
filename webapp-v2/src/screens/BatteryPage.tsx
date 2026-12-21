import { useEffect, useState } from "preact/hooks";
import { BATTERY_CHEMS, BatteryChemId, BatteryState, calInRange, chemInfo, fmtVolts, packMismatch, parseDecimal, validRange } from "../battery/battery";
import type { Volti } from "../state/useVolti";
import { PageHeader, Panel, Picker, Row, Section, Segmented, Slider, ToggleRow } from "../ui/kit";

/** Résumé affiché sur la ligne « Batterie » des Réglages. */
export function batterySub(b: BatteryState): string {
    if (!b.vin) return "Alimentée par USB";
    if (b.pct === null) return b.chem === "off" ? "Alimentation secteur" : "Mesure en cours…";
    return `${b.pct} % · ${fmtVolts(b.mv)}${b.low ? " · Faible" : ""}`;
}

/** Champs numériques avec leur bouton de validation. */
function NumberForm({
    fields,
    action,
    disabled,
    onSubmit,
}: {
    fields: { label: string; value: string }[];
    action: string;
    disabled?: boolean;
    onSubmit: (values: number[]) => void;
}) {
    const [texts, setTexts] = useState(() => fields.map((f) => f.value));
    // Valeurs relues dans l'enceinte
    const source = fields.map((f) => f.value).join("|");
    useEffect(() => setTexts(fields.map((f) => f.value)), [source]);
    const values = texts.map(parseDecimal);
    const ready = values.every((x) => x !== null);
    return (
        <form
            class="inline-form bat-form"
            onSubmit={(e) => {
                e.preventDefault();
                if (ready && !disabled) onSubmit(values as number[]);
            }}
        >
            {fields.map((f, i) => (
                <label key={f.label}>
                    <span>{f.label}</span>
                    <input
                        type="text"
                        inputMode="decimal"
                        value={texts[i]}
                        disabled={disabled}
                        onInput={(e) => {
                            const t = (e.target as HTMLInputElement).value;
                            setTexts((prev) => prev.map((x, j) => (j === i ? t : x)));
                        }}
                    />
                </label>
            ))}
            <button type="submit" class="primary-btn compact" disabled={disabled || !ready}>
                {action}
            </button>
        </form>
    );
}

/** Réglages › Batterie : charge, type de batterie, jauge LED et protection (CHAR_BAT). */
export function BatteryPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const b = v.battery;

    useEffect(() => v.refreshBattery(), []);

    if (!b) {
        return (
            <main class="screen">
                <PageHeader title="Batterie" onBack={onBack} />
                <p class="note warn">Cette enceinte ne mesure pas sa batterie.</p>
            </main>
        );
    }

    const off = !v.interactive;
    const chem = chemInfo(b.chem);
    const mismatch = packMismatch(b);
    const volts = (mv: number) => (mv / 1000).toFixed(1).replace(".", ",");

    const setCutoff = (on: boolean) => {
        if (
            on &&
            mismatch === "below" &&
            !window.confirm(`La tension actuelle (${fmtVolts(b.mv)}) est déjà sous le seuil : l'enceinte s'éteindra dans 10 secondes. Continuer ?`)
        ) {
            v.setBattery({}); // remet l'interrupteur en place
            return;
        }
        v.setBattery({ cutoff: on });
    };

    return (
        <main class="screen">
            <PageHeader title="Batterie" onBack={onBack} sub="Charge, type et protection" />

            <Panel class="pad">
                <div class="bat-level">
                    <strong>{b.pct !== null ? `${b.pct} %` : b.vin ? "Secteur" : "USB"}</strong>
                    <span>{b.vin ? fmtVolts(b.mv, 2) : "Aucune batterie détectée"}</span>
                </div>
                {b.pct !== null && (
                    <span class={`meter-bar bat-bar ${b.low ? "is-low" : ""}`}>
                        <i style={{ transform: `scaleX(${b.pct / 100})` }} />
                    </span>
                )}
                {b.low && <p class="note warn">Batterie faible. Rechargez-la bientôt.</p>}
                {mismatch && (
                    <p class="note warn">
                        {mismatch === "below" ? "Tension sous la plage choisie : batterie vide, ou" : "Tension au-dessus de la plage choisie :"} type ou
                        nombre de cellules à vérifier.
                    </p>
                )}
            </Panel>

            <Section title="Type de batterie">
                <Picker<BatteryChemId>
                    title="Type de batterie"
                    value={b.chem}
                    disabled={off}
                    options={BATTERY_CHEMS.map((c) => ({ value: c.id, label: c.label, desc: c.desc }))}
                    onChange={(id) => v.setBatteryPack(id, b.cells)}
                />
                {b.chem === "pb" && chem.cells && (
                    <Segmented
                        label="Tension nominale"
                        value={b.cells}
                        disabled={off}
                        options={chem.cells.map((n) => ({ value: n, label: `${n * 2} V` }))}
                        onChange={(n) => v.setBatteryPack("pb", n)}
                    />
                )}
                {(b.chem === "liion" || b.chem === "lifepo4") && chem.cells && (
                    <Panel class="pad">
                        <Slider
                            label="Cellules en série"
                            hint={`De ${fmtVolts(b.vmin)} (vide) à ${fmtVolts(b.vmax)} (pleine)`}
                            min={chem.cells[0]}
                            max={chem.cells[chem.cells.length - 1]}
                            step={1}
                            unit="S"
                            value={b.cells}
                            disabled={off}
                            onChange={(n) => v.setBatteryPack(b.chem, n)}
                        />
                    </Panel>
                )}
                {b.chem === "custom" && (
                    <Panel class="pad">
                        <NumberForm
                            fields={[
                                { label: "Vide (V)", value: volts(b.vmin) },
                                { label: "Pleine (V)", value: volts(b.vmax) },
                            ]}
                            action="Appliquer"
                            disabled={off}
                            onSubmit={([lo, hi]) => {
                                if (validRange(lo, hi)) v.setBatteryRange(lo, hi);
                                else v.toast("Entre 5 et 60 V, avec au moins 0,5 V d'écart", "error");
                            }}
                        />
                    </Panel>
                )}
            </Section>

            {b.chem !== "off" && (
                <>
                    <Section title="Affichage">
                        <Segmented
                            label="Précision de la charge"
                            value={b.step}
                            disabled={off}
                            options={[1, 5, 10].map((n) => ({ value: n, label: `Par ${n} %` }))}
                            onChange={(step) => v.setBattery({ step })}
                        />
                        <Panel class="list">
                            <ToggleRow
                                icon="light"
                                title="Jauge sur le bandeau"
                                sub="Appui court sur le bouton Power"
                                checked={b.led}
                                disabled={off}
                                onChange={(led) => v.setBattery({ led })}
                            />
                            <Row icon="play" title="Afficher la jauge maintenant" disabled={off || b.pct === null} onClick={v.showBattery} />
                        </Panel>
                        <Segmented
                            label="Style de la jauge"
                            value={b.ledStyle}
                            disabled={off || !b.led}
                            options={[
                                { value: "bar", label: "Barre" },
                                { value: "solid", label: "Couleur unie" },
                            ]}
                            onChange={(ledStyle) => v.setBattery({ ledStyle })}
                        />
                    </Section>

                    <Section title="Protection">
                        <Panel class="list">
                            <ToggleRow
                                icon="power"
                                title="Arrêt si batterie vide"
                                sub={`Éteint l'enceinte après 10 s sous ${fmtVolts(b.vmin)}`}
                                checked={b.cutoff}
                                disabled={off}
                                onChange={setCutoff}
                            />
                        </Panel>
                    </Section>
                </>
            )}

            {v.expert && (
                <Section title="Mesure">
                    <Panel class="pad">
                        <p class="note">Mesurez la batterie au multimètre et saisissez la tension lue pour corriger l'affichage.</p>
                        <NumberForm
                            fields={[{ label: "Tension lue (V)", value: "" }]}
                            action="Étalonner"
                            disabled={off || !b.vin}
                            onSubmit={([x]) => {
                                if (calInRange(b, x)) v.calibrateBattery(x);
                                else v.toast("Écart de plus de 20 % : vérifiez la résistance du pont", "error");
                            }}
                        />
                        <NumberForm
                            fields={[{ label: "Résistance haute du pont (kΩ)", value: String(b.rtop) }]}
                            action="Appliquer"
                            disabled={off}
                            onSubmit={([k]) => {
                                if (Number.isInteger(k) && k >= 10 && k <= 2000) v.setBattery({ rtop: k });
                                else v.toast("Valeur entière entre 10 et 2000 kΩ", "error");
                            }}
                        />
                    </Panel>
                    <Panel class="list">
                        <Row icon="meter" title="Tension sur la broche" value={`${b.pinMv} mV`} />
                        <Row icon="level" title="Charge brute" value={b.rawPct !== null ? `${b.rawPct} %` : "—"} />
                        <Row
                            icon="ruler"
                            title="Étalonnage"
                            sub={b.cal === 1000 ? undefined : "Appuyer pour l'effacer"}
                            value={`× ${(b.cal / 1000).toFixed(3).replace(".", ",")}`}
                            disabled={off}
                            onClick={b.cal === 1000 ? undefined : () => v.calibrateBattery(null)}
                        />
                        <Row
                            icon="reset"
                            title="Réinitialiser la batterie"
                            sub="Type, affichage, protection et étalonnage"
                            tone="danger"
                            disabled={off}
                            onClick={() => window.confirm("Réinitialiser les réglages de la batterie ?") && v.resetBattery()}
                        />
                    </Panel>
                </Section>
            )}
        </main>
    );
}
