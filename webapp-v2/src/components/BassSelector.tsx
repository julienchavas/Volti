import { BASS_MODES, bassFallback } from "../sound/catalog";
import type { Volti } from "../state/useVolti";
import { DspParams } from "../types/volti";
import { Icon } from "../ui/icons";
import { Section } from "../ui/kit";

const num = (x: number, d = 0) => x.toFixed(d).replace(".", ",");

/** Résumé chiffré du moteur (mode Expert), à partir des paramètres réellement appliqués. */
function techLine(p: DspParams): string {
    if (p.bass_gain <= 0.01 && p.harm_mix <= 0.01) return `Coupure ${num(p.sub_freq)} Hz · moteur inactif`;
    return [
        `Boost +${num(p.bass_gain, 1)} dB sous ${num(p.bass_freq)} Hz`,
        `coupure ${num(p.sub_freq)} Hz`,
        `harmoniques ${num(p.harm_mix * 100)} %`,
        `AGC ${num(p.dyn_thresh, 1)} dBFS × ${num(p.dyn_ratio, 2)}`,
        `${num(p.att_ms, 1)} → ${num(p.rel_ms)} ms`,
    ].join(" · ");
}

/**
 * Sélecteur du moteur de graves : 6 préréglages + « Personnalisé » (→ page Moteur).
 * « Personnalisé » réservé au mode Expert. Mode simple : explication d'une ligne. Mode Expert : explication complète + valeurs.
 */
export function BassSelector({ v, onCustomize }: { v: Volti; onCustomize: () => void }) {
    const { interactive, expert } = v;
    const current = BASS_MODES.find((m) => m.id === v.bassMode) ?? null;
    const custom = current === null;
    const fromProfile = custom && v.activeProfile?.startsWith("factory:");

    return (
        <Section title="Graves" action={<span class="ice-tag">Psycho-acoustique · AGC</span>}>
            <div class="bass-grid" role="radiogroup" aria-label="Moteur de graves">
                {BASS_MODES.map((m) => (
                    <button
                        key={m.id}
                        role="radio"
                        aria-checked={v.bassMode === m.id}
                        class={`bass-tile ${v.bassMode === m.id ? "on" : ""}`}
                        disabled={!interactive}
                        onClick={() => v.applyBassPreset(m.id)}
                    >
                        {m.label}
                    </button>
                ))}
            </div>

            {expert && (
            <div class={`bass-custom ${custom && !fromProfile ? "on" : ""}`}>
                <span class="bass-custom-text">
                    <strong>Personnalisé</strong>
                    <small>{custom ? "Vos propres réglages sont actifs" : "Réglez vous-même le moteur"}</small>
                </span>
                <button class="bass-custom-btn" onClick={onCustomize} aria-label="Régler le moteur de graves">
                    <Icon name="settings" size={18} />
                    Régler
                </button>
            </div>
            )}

            <div class="bass-explain">
                {expert ? (
                    <>
                        <p>
                            {current
                                ? current.long
                                : fromProfile
                                  ? `${bassFallback(v.activeProfile).desc} : un réglage dédié, différent des 6 modes ci-dessus.`
                                  : "Réglages manuels du moteur : extraction des graves, harmoniques 2f/3f et contrôle dynamique (AGC)."}
                        </p>
                        <code>{techLine(v.state.p)}</code>
                    </>
                ) : (
                    <p>
                        {current
                            ? current.short
                            : fromProfile
                              ? `${bassFallback(v.activeProfile).desc}.`
                              : "Réglage personnalisé (modifiable en mode Expert)."}
                    </p>
                )}
            </div>
        </Section>
    );
}
