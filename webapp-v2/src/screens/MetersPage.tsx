import { useEffect, useState } from "preact/hooks";
import type { Volti } from "../state/useVolti";
import type { MeterFrame } from "../types/volti";
import { PageHeader, Panel, Section } from "../ui/kit";

const FLOOR_DB = -48;
const toDb = (x: number) => 20 * Math.log10(x / 255);
/** Position 0–1 sur une échelle de −48 à 0 dBFS. */
const pos = (x: number) => (x > 0 ? Math.max(0, Math.min(1, 1 - toDb(x) / FLOOR_DB)) : 0);
const fmtDb = (x: number) => (x > 0 ? `${Math.max(FLOOR_DB, Math.round(toDb(x)))} dB`.replace("-", "−") : "—");

/** Trame simulée (démo) : un temps fort toutes les 500 ms. */
function demoFrame(t: number): MeterFrame {
    const env = 0.6 ** (t % 5);
    const n = () => Math.random() * 20;
    const lvl = 70 + 120 * env;
    return {
        l: lvl + n(),
        r: lvl + n(),
        b: 50 + 170 * env,
        m: 100 + 30 * Math.sin(t / 7) + n(),
        h: 55 + 2 * n(),
        lim: env > 0.9 ? 70 : 0,
    };
}

/** Indicateurs en direct : niveaux du DSP via CHAR_METER (abonnement seulement pendant l'affichage). */
export function MetersPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const [m, setM] = useState<MeterFrame | null>(null);
    const [ok, setOk] = useState<boolean | null>(null);

    useEffect(() => {
        if (!v.connected) {
            setOk(true);
            let t = 0;
            const id = window.setInterval(() => setM(demoFrame(t++)), 100);
            return () => window.clearInterval(id);
        }
        let alive = true;
        void v.watchMeter((f) => alive && setM(f)).then((res) => alive && setOk(res));
        return () => {
            alive = false;
            void v.watchMeter(null);
        };
    }, [v.connected]);

    const f = m ?? { l: 0, r: 0, b: 0, m: 0, h: 0, lim: 0 };
    const silent = f.l === 0 && f.r === 0;

    return (
        <main class="screen">
            <PageHeader title="Indicateurs en direct" onBack={onBack} sub="Ce que l'enceinte joue, en temps réel" />
            {ok === false ? (
                <p class="note warn">Mettez à jour l'enceinte pour afficher les indicateurs.</p>
            ) : (
                <>
                    <Section title="Niveau de sortie">
                        <Panel class="pad meters">
                            {(["l", "r"] as const).map((k) => (
                                <div key={k} class="meter-row">
                                    <span class="meter-label">{k === "l" ? "G" : "D"}</span>
                                    <span class="meter-bar">
                                        <i style={{ transform: `scaleX(${pos(f[k])})` }} />
                                    </span>
                                    <span class="meter-val">{fmtDb(f[k])}</span>
                                </div>
                            ))}
                        </Panel>
                    </Section>

                    <Section title="Limiteur">
                        <Panel class="pad meters">
                            <div class="meter-row">
                                <span class="meter-bar is-lim">
                                    <i style={{ transform: `scaleX(${f.lim / 255})` }} />
                                </span>
                                <span class="meter-val">{f.lim > 0 ? `${Math.round((f.lim / 255) * 100)} %` : "Au repos"}</span>
                            </div>
                        </Panel>
                    </Section>

                    <Section title="Spectre">
                        <Panel class="pad meter-spectrum">
                            {(
                                [
                                    ["b", "Graves"],
                                    ["m", "Médiums"],
                                    ["h", "Aigus"],
                                ] as const
                            ).map(([k, label]) => (
                                <div key={k} class={`meter-col ${k === "b" ? "is-bass" : ""}`}>
                                    <span class="meter-tube">
                                        <i style={{ transform: `scaleY(${pos(f[k])})` }} />
                                    </span>
                                    <span class="meter-label">{label}</span>
                                </div>
                            ))}
                        </Panel>
                    </Section>

                    <p class="note">{ok === null ? "Connexion aux indicateurs…" : silent ? "Aucun son en cours." : "Échelle de −48 à 0 dB (pleine puissance)."}</p>
                </>
            )}
        </main>
    );
}
