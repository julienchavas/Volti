import { useRef, useState } from "preact/hooks";
import { CurveChart } from "../components/CurveChart";
import { CalFit, compensateMic, demoResponse, fitCalibration, measureRoom, RoomResponse, validRatio } from "../dsp/autoCal";
import { phoneMicResponse } from "../native/micInfo";
import type { Volti } from "../state/useVolti";
import { Icon } from "../ui/icons";
import { PageHeader, Panel, ToggleRow } from "../ui/kit";

type Phase =
    | { k: "intro" }
    | { k: "run"; label: string; pct: number }
    | { k: "done"; fit: CalFit; mic: string | null }
    | { k: "error"; msg: string };

const wait = (ms: number) => new Promise((r) => setTimeout(r, ms));

/** Calibration de la pièce : mesure au micro du téléphone, aperçu, puis écriture dans la banque `cal`. */
export function AutoCalPage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const [phase, setPhase] = useState<Phase>({ k: "intro" });
    const cancel = useRef(false);
    const hasCal = v.calBands.some((b) => b.enabled && Math.abs(b.gain) > 0.01);

    // Appelée directement par le clic : measureRoom crée l'AudioContext avant tout `await`.
    const run = async () => {
        cancel.current = false;
        setPhase({ k: "run", label: "Accès au micro…", pct: 0 });
        const live = v.connected;
        const wasBypass = v.state.p.bypass >= 0.5;
        try {
            let res: RoomResponse;
            let mic: string | null = null;
            if (live) {
                // DSP contourné : on mesure l'enceinte et la pièce seules, sans l'ancienne calibration.
                if (!wasBypass) v.setFlag("bypass", true);
                res = await measureRoom((label, pct) => setPhase({ k: "run", label, pct }), () => cancel.current);
                const known = await phoneMicResponse();
                if (known) {
                    res = compensateMic(res, known.points);
                    mic = known.name;
                }
            } else {
                for (let p = 5; p <= 100; p += 5) {
                    await wait(150);
                    if (cancel.current) throw new Error("cancelled");
                    setPhase({ k: "run", label: p <= 20 ? "Écoute du silence…" : "Mesure en cours…", pct: p });
                }
                res = demoResponse();
            }
            if (validRatio(res) < 0.6) throw new Error("weak");
            setPhase({ k: "done", fit: fitCalibration(res), mic });
        } catch (e) {
            const err = e as Error;
            if (err.message === "cancelled") setPhase({ k: "intro" });
            else
                setPhase({
                    k: "error",
                    msg:
                        err.name === "NotAllowedError"
                            ? "L'accès au micro a été refusé. Autorisez-le dans les réglages du téléphone, puis recommencez."
                            : err.message === "weak"
                              ? "Le bruit de test n'a pas été entendu. Vérifiez que le téléphone joue bien sur Volti en Bluetooth, puis montez le volume."
                              : "La mesure n'a pas pu démarrer sur cet appareil.",
                });
        } finally {
            if (live && !wasBypass) v.setFlag("bypass", false);
        }
    };

    const apply = (fit: CalFit) => {
        v.applyCalBands(fit.bands);
        v.toast(fit.count ? `Calibration appliquée : ${fit.count} correction(s)` : "Aucune correction nécessaire");
        onBack();
    };

    return (
        <main class="screen">
            <PageHeader title="Calibration de la pièce" onBack={onBack} sub="Mesure avec le micro du téléphone" />

            {phase.k === "intro" && (
                <>
                    {hasCal && (
                        <Panel class="list">
                            <ToggleRow
                                icon="ruler"
                                title="Appliquer la calibration"
                                sub="Correction déjà enregistrée dans l'enceinte"
                                checked={v.calEnabled}
                                accent="ice"
                                disabled={!v.interactive}
                                onChange={v.setCalEnabled}
                            />
                        </Panel>
                    )}
                    <Panel class="pad cal-intro">
                        <ol class="cal-steps">
                            <li>Faites jouer le téléphone sur Volti en Bluetooth, musique en pause.</li>
                            <li>Tenez-le à votre place d'écoute, à hauteur d'oreille, micro vers l'enceinte.</li>
                            <li>Volume moyen, puis silence dans la pièce pendant 10 secondes.</li>
                        </ol>
                        <button class="primary-btn" disabled={!v.interactive} onClick={() => void run()}>
                            {hasCal ? "Mesurer à nouveau" : "Lancer la mesure"}
                        </button>
                    </Panel>
                    <p class="note">
                        Seuls les excès de graves et de bas-médiums dus à la pièce (50 Hz – 1 kHz) sont atténués. La mesure
                        remplace la calibration actuelle.
                    </p>
                </>
            )}

            {phase.k === "run" && (
                <Panel class="pad ota-progress">
                    <div class="ota-head">
                        <span class="ota-icon">
                            <Icon name="mic" size={22} />
                        </span>
                        <div>
                            <strong>{phase.label}</strong>
                            <span class="row-sub">Gardez le téléphone immobile</span>
                        </div>
                        <span class="ota-pct">{Math.round(phase.pct)} %</span>
                    </div>
                    <div class="ota-bar">
                        <i style={{ width: `${phase.pct}%` }} />
                    </div>
                    <div class="ota-actions">
                        <button class="text-btn" onClick={() => (cancel.current = true)}>
                            Annuler
                        </button>
                    </div>
                </Panel>
            )}

            {phase.k === "done" && (
                <>
                    <Panel class="curve-panel">
                        <CurveChart params={v.state.p} bands={phase.fit.bands.filter((b) => b.enabled)} bandsOnly measured={phase.fit.measured} tone="ice" />
                    </Panel>
                    <p class="note">
                        {phase.fit.count
                            ? `${phase.fit.count} correction(s), jusqu'à −${phase.fit.maxCut.toFixed(1)} dB.`
                            : "Votre pièce ne demande aucune correction dans les graves."}{" "}
                        {phase.mic
                            ? `Micro du téléphone compensé (${phase.mic}, courbe du fabricant).`
                            : "Micro du téléphone non compensé : son fabricant ne fournit pas sa courbe, les graves sous 100 Hz peuvent être un peu sous-corrigés."}
                    </p>
                    <div class="ota-actions">
                        <button class="text-btn" onClick={() => setPhase({ k: "intro" })}>
                            Recommencer
                        </button>
                        <button class="primary-btn compact" disabled={!v.interactive} onClick={() => apply(phase.fit)}>
                            Appliquer
                        </button>
                    </div>
                </>
            )}

            {phase.k === "error" && (
                <Panel class="pad ota-progress error">
                    <div class="ota-head">
                        <span class="ota-icon">
                            <Icon name="info" size={22} />
                        </span>
                        <div>
                            <strong>Mesure impossible</strong>
                            <span class="row-sub">{phase.msg}</span>
                        </div>
                    </div>
                    <div class="ota-actions">
                        <button class="primary-btn compact" onClick={() => setPhase({ k: "intro" })}>
                            Recommencer
                        </button>
                    </div>
                </Panel>
            )}
        </main>
    );
}
