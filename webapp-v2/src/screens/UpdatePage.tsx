import { useRef } from "preact/hooks";
import type { Volti } from "../state/useVolti";
import type { OtaPhase } from "../update/otaTransfer";
import { APP_BUILD, RELEASES_PAGE, formatSize, openExternal } from "../update/updates";
import { Icon } from "../ui/icons";
import { PageHeader, Panel, Row, Section } from "../ui/kit";

const PHASE_LABEL: Record<OtaPhase, string> = {
    idle: "",
    download: "Téléchargement…",
    prepare: "Préparation de l'enceinte…",
    send: "Envoi à l'enceinte…",
    verify: "Vérification…",
    reboot: "Redémarrage de l'enceinte…",
    error: "Mise à jour interrompue",
};

/** « il y a 5 min », « il y a 2 h », « jamais ». */
function ago(ts: number): string {
    if (!ts) return "jamais";
    const min = Math.round((Date.now() - ts) / 60000);
    if (min < 1) return "à l'instant";
    if (min < 60) return `il y a ${min} min`;
    const h = Math.round(min / 60);
    return h < 48 ? `il y a ${h} h` : `il y a ${Math.round(h / 24)} j`;
}

/** Résumé pour la ligne « Mise à jour » des Réglages. */
export function updateSub(v: Volti): string {
    const u = v.updates;
    if (u.busy) return PHASE_LABEL[u.ota.phase];
    if (u.fwAvailable) return `Enceinte : version ${u.manifest?.fw.version} disponible`;
    if (u.appAvailable) return `Application : version ${u.manifest?.app.version} disponible`;
    if (u.otaSupported === false) return "Mise à jour par câble nécessaire";
    return u.device ? `À jour · version ${u.device.fw}` : "Enceinte et application";
}

export const hasUpdate = (v: Volti) => v.updates.fwAvailable || v.updates.appAvailable;

export function UpdatePage({ v, onBack }: { v: Volti; onBack: () => void }) {
    const u = v.updates;
    const fileRef = useRef<HTMLInputElement>(null);
    const { ota } = u;
    const running = ota.phase !== "idle";

    const pct = ota.total ? Math.floor((ota.sent / ota.total) * 100) : 0;
    let eta = "";
    if (ota.phase === "send" && ota.startedAt && ota.sent > 0) {
        const rate = ota.sent / ((Date.now() - ota.startedAt) / 1000);
        const left = Math.max(0, Math.round((ota.total - ota.sent) / rate));
        eta = left >= 60 ? `≈ ${Math.ceil(left / 60)} min restantes` : `≈ ${left} s restantes`;
    }

    return (
        <main class="screen">
            <PageHeader title="Mise à jour" onBack={onBack} sub="Enceinte et application" />

            {running ? (
                <Panel class={`pad ota-progress ${ota.phase}`}>
                    <div class="ota-head">
                        <span class="ota-icon">
                            <Icon name={ota.phase === "error" ? "info" : ota.phase === "reboot" ? "check" : "upload"} size={22} />
                        </span>
                        <div>
                            <strong>{PHASE_LABEL[ota.phase]}</strong>
                            <span class="row-sub">
                                {ota.phase === "error"
                                    ? ota.error
                                    : ota.version && ota.version !== "local"
                                      ? `Version ${ota.version}`
                                      : "Fichier local"}
                            </span>
                        </div>
                        {(ota.phase === "send" || ota.phase === "verify") && <span class="ota-pct">{pct} %</span>}
                    </div>
                    {ota.phase !== "error" && (
                        <div class={`ota-bar ${ota.phase === "send" ? "" : "indeterminate"}`}>
                            <i style={{ width: `${ota.phase === "send" ? pct : 100}%` }} />
                        </div>
                    )}
                    {ota.phase === "send" && (
                        <p class="ota-meta">
                            {formatSize(ota.sent)} / {formatSize(ota.total)} {eta && `· ${eta}`}
                        </p>
                    )}
                    {ota.phase === "reboot" ? (
                        <p class="note">L'enceinte installe la nouvelle version et redémarre. L'application va s'y reconnecter.</p>
                    ) : ota.phase === "error" ? (
                        <p class="note">L'enceinte garde sa version actuelle et fonctionne normalement.</p>
                    ) : (
                        <p class="note">Gardez l'application ouverte et le téléphone près de l'enceinte. La musique peut continuer.</p>
                    )}
                    <div class="ota-actions">
                        {u.busy && ota.phase !== "verify" && (
                            <button class="text-btn danger" onClick={u.cancelOta}>
                                Annuler
                            </button>
                        )}
                        {ota.phase === "error" && (
                            <>
                                <button class="text-btn" onClick={u.dismissOta}>
                                    Fermer
                                </button>
                                {u.fwAvailable && (
                                    <button class="primary-btn compact" onClick={() => void u.startFirmwareUpdate()}>
                                        Réessayer
                                    </button>
                                )}
                            </>
                        )}
                    </div>
                </Panel>
            ) : u.otaSupported === false ? (
                <Panel class="pad ota-hero">
                    <span class="ota-icon muted">
                        <Icon name="chip" size={22} />
                    </span>
                    <strong>Mise à jour par câble nécessaire</strong>
                    <p class="note">
                        Le logiciel de cette enceinte est antérieur à la mise à jour Bluetooth. Une mise à jour par USB
                        est nécessaire une seule fois ; les suivantes se feront depuis l'application.
                    </p>
                </Panel>
            ) : u.fwAvailable && u.manifest ? (
                <Panel class="pad ota-hero available">
                    <span class="ota-icon gold">
                        <Icon name="upload" size={22} />
                    </span>
                    <strong>Version {u.manifest.fw.version} disponible</strong>
                    <span class="row-sub">
                        Installée : {u.device?.fw}
                        {u.fwBuild ? ` · ${formatSize(u.fwBuild.size)}` : ""}
                        {u.manifest.fw.date ? ` · ${new Date(u.manifest.fw.date).toLocaleDateString()}` : ""}
                    </span>
                    {!!u.manifest.fw.notes?.length && (
                        <ul class="release-notes">
                            {u.manifest.fw.notes.map((n) => (
                                <li key={n}>{n}</li>
                            ))}
                        </ul>
                    )}
                    {u.fwNeedsApp ? (
                        <p class="note warn">Mettez d'abord l'application à jour : cette version de l'enceinte en a besoin.</p>
                    ) : (
                        <p class="note">Environ 1 minute. La musique peut continuer pendant l'envoi.</p>
                    )}
                    <button class="primary-btn" disabled={u.fwNeedsApp || !v.interactive} onClick={() => void u.startFirmwareUpdate()}>
                        Installer sur l'enceinte
                    </button>
                </Panel>
            ) : (
                <Panel class="pad ota-hero">
                    <span class="ota-icon ok">
                        <Icon name="check" size={22} />
                    </span>
                    <strong>{u.device ? "Votre enceinte est à jour" : "Version de l'enceinte inconnue"}</strong>
                    <span class="row-sub">
                        {u.device ? `Version ${u.device.fw}` : "Connectez l'enceinte pour vérifier"}
                        {u.checkError ? ` · ${u.checkError}` : ""}
                    </span>
                </Panel>
            )}

            <Section title="Application">
                <Panel class="list">
                    {u.appAvailable && u.manifest ? (
                        <Row
                            icon="upload"
                            tone="gold"
                            title={`Version ${u.manifest.app.version} disponible`}
                            sub={`Installée : ${u.appVersion} · s'ouvre dans le navigateur`}
                            chevron
                            onClick={() => openExternal(u.manifest?.app.page || RELEASES_PAGE)}
                        />
                    ) : (
                        <Row icon="check" title="Application" value={APP_BUILD ? `${u.appVersion} · ${APP_BUILD}` : u.appVersion} />
                    )}
                    {u.appTooOldForDevice && (
                        <Row icon="info" title="Enceinte à mettre à jour" sub="Certaines fonctions de l'application l'exigent" />
                    )}
                    <Row
                        icon="reset"
                        title={u.checking ? "Recherche en cours…" : "Rechercher des mises à jour"}
                        sub={`Dernière vérification : ${ago(u.checkedAt)}`}
                        disabled={u.checking || u.busy}
                        onClick={u.checkUpdates}
                    />
                </Panel>
            </Section>

            {v.expert && (
                <Section title="Détails">
                    <Panel class="list">
                        <Row icon="chip" title="Puce" value={u.device ? `${u.device.chip.toUpperCase()} · carte r${u.device.hw}` : "—"} />
                        <Row icon="info" title="Partition active" value={u.device?.part ?? "—"} />
                        <Row icon="terminal" title="Protocole BLE" value={u.device ? `v${u.device.proto}` : "—"} />
                        {u.device?.idf && <Row icon="terminal" title="ESP-IDF" value={u.device.idf} />}
                        <Row
                            icon="upload"
                            title="Installer un fichier .bin"
                            sub="Firmware compilé localement (build/a2dp_dsp.bin)"
                            chevron
                            disabled={!v.interactive || u.busy || u.otaSupported !== true}
                            onClick={() => fileRef.current?.click()}
                        />
                    </Panel>
                    <input
                        ref={fileRef}
                        type="file"
                        accept=".bin,application/octet-stream"
                        hidden
                        onChange={(e) => {
                            const input = e.target as HTMLInputElement;
                            const f = input.files?.[0];
                            input.value = "";
                            if (f && window.confirm(`Installer « ${f.name} » sur l'enceinte ?`)) void u.startFirmwareUpdate(f);
                        }}
                    />
                </Section>
            )}
        </main>
    );
}
