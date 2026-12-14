import { NowPlaying } from "../components/NowPlaying";
import { VolumeDial } from "../components/VolumeDial";
import { ACTIVE_SOURCE, BASS_MODES, bassFallback, FACTORY_PROFILES, SOURCES } from "../sound/catalog";
import type { Volti } from "../state/useVolti";
import { Icon } from "../ui/icons";
import { Panel, Picker, Section, Segmented, ToggleRow } from "../ui/kit";

/** Onglet Écoute : l'essentiel au quotidien (volume, lecture, source, profil). */
export function ListenScreen({
    v,
    onOpenSound,
    onOpenEngine,
}: {
    v: Volti;
    onOpenSound: () => void;
    onOpenEngine: () => void;
}) {
    const { state, interactive } = v;
    const pcmTx = state.codec === "pcm_tx";
    const bypass = state.p.bypass >= 0.5;

    return (
        <main class="screen">
            <div class="stage">
                <VolumeDial
                    value={v.volume}
                    disabled={!interactive}
                    caption={v.avrcVolume || v.demo ? "Volume" : "Volume (enceinte)"}
                    onChange={v.setVolume}
                />
                <p class="stage-source">
                    <i class={state.act > 0 ? "live" : ""} />
                    {interactive ? ACTIVE_SOURCE[state.act] ?? "En veille" : "Hors ligne"}
                </p>
            </div>

            <Panel>
                <NowPlaying media={v.media} disabled={!interactive} onCommand={v.mediaCommand} />
            </Panel>

            <Section title="Source">
                <Segmented
                    label="Source audio"
                    value={state.src}
                    disabled={!interactive}
                    onChange={(idx) => v.setSource(idx, SOURCES[idx].mode)}
                    options={SOURCES.map((s, i) => ({
                        value: i,
                        label: s.label,
                        disabled: pcmTx && (s.mode === "aux" || s.mode === "mix"),
                    }))}
                />
            </Section>

            <Section
                title="Profil sonore"
                action={
                    <button class="title-aside" onClick={onOpenSound}>
                        Personnaliser
                        <Icon name="chevronRight" size={14} />
                    </button>
                }
            >
                <Picker<string>
                    title="Profil sonore"
                    value={v.activeProfile}
                    current={{ label: "Réglage libre", desc: "Aucun profil appliqué" }}
                    disabled={!interactive}
                    options={[
                        ...FACTORY_PROFILES.map((p) => ({ value: `factory:${p.id}`, label: p.label, desc: p.hint })),
                        ...v.profiles.map((p) => ({ value: `user:${p.name}`, label: p.name, desc: "Mon profil" })),
                    ]}
                    onChange={(id) => {
                        if (id.startsWith("factory:")) v.applyFactoryProfile(id.slice(8));
                        else {
                            const prof = v.profiles.find((p) => `user:${p.name}` === id);
                            if (prof) v.applyProfile(prof);
                        }
                    }}
                />
            </Section>

            <Section title="Graves" action={<span class="ice-tag">Psycho-acoustique · AGC</span>}>
                <Picker<string>
                    title="Graves"
                    value={v.bassMode}
                    current={bassFallback(v.activeProfile)}
                    disabled={!interactive}
                    options={BASS_MODES.map((m) => ({ value: m.id, label: m.label, desc: m.short }))}
                    onChange={v.applyBassPreset}
                    footer={
                        v.expert
                            ? (close) => (
                                  <button
                                      class="sheet-link"
                                      onClick={() => {
                                          close();
                                          window.setTimeout(onOpenEngine, 200);
                                      }}
                                  >
                                      <span class="picker-text">
                                          <strong>Personnalisé</strong>
                                          <small>Régler soi-même le moteur de graves</small>
                                      </span>
                                      <Icon name="chevronRight" size={18} />
                                  </button>
                              )
                            : undefined
                    }
                />
            </Section>

            <Panel class="list">
                <ToggleRow
                    icon="shield"
                    title="Confort d'écoute"
                    sub="Adoucit les aigus agressifs, idéal en écoute longue"
                    checked={state.p.comfort >= 0.5}
                    disabled={!interactive}
                    accent="emerald"
                    onChange={(on) => v.setFlag("comfort", on)}
                />
                {v.fx && (
                    <>
                        <ToggleRow
                            icon="loudness"
                            title="Loudness"
                            sub="Préserve graves et aigus quand le volume est bas"
                            checked={state.p.loudness >= 0.5}
                            disabled={!interactive}
                            accent="ice"
                            onChange={(on) => v.setFlag("loudness", on)}
                        />
                        <ToggleRow
                            icon="moon"
                            title="Mode nuit"
                            sub="Resserre l'écart entre passages forts et faibles"
                            checked={state.p.night >= 0.5}
                            disabled={!interactive}
                            accent="emerald"
                            onChange={(on) => v.setFlag("night", on)}
                        />
                        <ToggleRow
                            icon="dialogue"
                            title="Voix claires"
                            sub="Fait ressortir les dialogues des vidéos et podcasts"
                            checked={state.p.voice >= 0.5}
                            disabled={!interactive}
                            accent="emerald"
                            onChange={(on) => v.setFlag("voice", on)}
                        />
                    </>
                )}
            </Panel>

            <button
                class={`compare-btn ${v.comparing ? "held" : ""}`}
                disabled={!interactive || (bypass && !v.comparing)}
                onPointerDown={(e) => {
                    (e.currentTarget as HTMLElement).setPointerCapture(e.pointerId);
                    v.compareStart();
                }}
                onPointerUp={v.compareEnd}
                onPointerCancel={v.compareEnd}
                onContextMenu={(e) => e.preventDefault()}
            >
                <Icon name="compare" size={20} />
                <span>
                    <strong>{v.comparing ? "Son d'origine" : "Maintenir pour comparer"}</strong>
                    <small>{v.comparing ? "Relâchez pour retrouver le son Volti" : "Entendez la différence sans le traitement"}</small>
                </span>
            </button>
        </main>
    );
}
