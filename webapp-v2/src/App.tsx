import { useEffect, useState } from "preact/hooks";
import { ConnectScreen } from "./screens/ConnectScreen";
import { KaraokeScreen } from "./screens/KaraokeScreen";
import { ListenScreen } from "./screens/ListenScreen";
import { SettingsPage, SettingsScreen } from "./screens/SettingsScreen";
import { hasUpdate } from "./screens/UpdatePage";
import { SoundScreen } from "./screens/SoundScreen";
import { useVolti } from "./state/useVolti";
import { Icon, IconName } from "./ui/icons";

type Tab = "listen" | "sound" | "karaoke" | "settings";

const TABS: { id: Tab; label: string; icon: IconName }[] = [
    { id: "listen", label: "Écoute", icon: "listen" },
    { id: "sound", label: "Son", icon: "sound" },
    { id: "karaoke", label: "Karaoké", icon: "mic" },
    { id: "settings", label: "Réglages", icon: "settings" },
];

const SYNC_TEXT = { synced: "Synchronisé", pending: "Envoi…", stale: "Non confirmé" } as const;

export function App() {
    const v = useVolti();
    // Raccourcis de développement : ?demo ouvre la démo, ?tab=son|karaoke|settings choisit l'onglet, &page=lights|fixtures… la sous-page Réglages
    const params = new URLSearchParams(window.location.search);
    const [tab, setTab] = useState<Tab>(() => {
        const t = params.get("tab");
        return t === "sound" || t === "karaoke" || t === "settings" ? t : "listen";
    });
    const [settingsPage, setSettingsPage] = useState<SettingsPage>(() => (params.get("page") as SettingsPage | null) ?? "home");
    /** Onglet d'origine quand la page Moteur ou Batterie est ouverte depuis un autre onglet. */
    const [engineFrom, setEngineFrom] = useState<Tab | null>(null);
    const [autoConnect, setAutoConnect] = useState(!params.has("demo"));
    const pcmTx = v.state.codec === "pcm_tx";

    useEffect(() => {
        if (params.has("demo")) v.startDemo();
    }, []);

    useEffect(() => {
        if (pcmTx && tab === "karaoke") setTab("listen");
    }, [pcmTx, tab]);

    useEffect(() => window.scrollTo({ top: 0 }), [tab]);

    const openEngine = () => {
        setEngineFrom(tab);
        setSettingsPage("dsp");
        setTab("settings");
    };

    const openBattery = () => {
        setEngineFrom(tab === "settings" ? null : tab);
        setSettingsPage("battery");
        setTab("settings");
    };

    const selectTab = (t: Tab) => {
        setEngineFrom(null);
        if (t === "settings") setSettingsPage("home");
        setTab(t);
    };

    const toasts = (
        <div class="toasts" role="status" aria-live="polite">
            {v.toasts.map((t) => (
                <div key={t.id} class={`toast ${t.kind}`}>
                    {t.kind === "error" && <Icon name="info" size={18} />}
                    {t.text}
                </div>
            ))}
        </div>
    );

    if (!v.interactive) {
        return (
            <>
                <ConnectScreen
                    client={v.client}
                    autoConnect={autoConnect}
                    onDemo={() => {
                        setAutoConnect(false);
                        setTab("listen");
                        v.startDemo();
                    }}
                />
                {toasts}
            </>
        );
    }

    const status = v.demo
        ? { cls: "demo", text: "Démo" }
        : v.sync === "unsupported"
          ? { cls: "synced", text: "Connectée" }
          : { cls: v.sync, text: SYNC_TEXT[v.sync] };

    return (
        <div class="app">
            <header class="appbar">
                <div class="appbar-id">
                    <Icon name="logo" size={20} class="appbar-mark" />
                    <strong>{v.state.name}</strong>
                </div>
                {v.battery?.pct != null && (
                    <button
                        class={`bat-chip ${v.battery.low ? "low" : ""}`}
                        aria-label={`Batterie ${v.battery.pct} %${v.battery.low ? ", faible" : ""}`}
                        onClick={openBattery}
                    >
                        <Icon name="battery" size={18} />
                        {v.battery.pct} %
                    </button>
                )}
                <span class={`status ${status.cls}`} title="Les réglages sont sauvegardés dans l'enceinte 5 s après chaque changement">
                    <i />
                    {status.text}
                </span>
                <button
                    class="icon-btn"
                    aria-label={v.connected ? "Changer d'enceinte" : "Quitter la démo"}
                    onClick={() => {
                        setAutoConnect(false);
                        v.leave();
                    }}
                >
                    <Icon name="bluetooth" />
                </button>
            </header>

            <div key={tab} class="view">
                {tab === "listen" && <ListenScreen v={v} onOpenSound={() => selectTab("sound")} onOpenEngine={openEngine} />}
                {tab === "sound" && <SoundScreen v={v} onOpenEngine={openEngine} />}
                {tab === "karaoke" && <KaraokeScreen v={v} />}
                {tab === "settings" && (
                    <SettingsScreen
                        v={v}
                        page={settingsPage}
                        setPage={setSettingsPage}
                        onBack={
                            engineFrom
                                ? () => {
                                      setSettingsPage("home");
                                      selectTab(engineFrom);
                                  }
                                : undefined
                        }
                    />
                )}
            </div>

            <nav class="tabbar" role="tablist">
                {TABS.filter((t) => !(pcmTx && t.id === "karaoke")).map((t) => (
                    <button
                        key={t.id}
                        role="tab"
                        aria-selected={tab === t.id}
                        class={tab === t.id ? "on" : ""}
                        onClick={() => selectTab(t.id)}
                    >
                        <Icon name={t.icon} size={22} />
                        {t.id === "settings" && hasUpdate(v) && <i class="tab-dot" aria-label="Mise à jour disponible" />}
                        <span>{t.label}</span>
                    </button>
                ))}
            </nav>
            {toasts}
        </div>
    );
}
