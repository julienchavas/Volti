import { useEffect, useRef, useState } from "preact/hooks";
import { DiscoveredDevice, VoltiBleClient } from "../ble/voltiBle";

interface Props {
    client: VoltiBleClient;
    suppressAutoConnect: boolean;
    onConnectedTransition: () => void;
    onDemo: () => void;
}

function rssiBars(rssi?: number): number {
    if (rssi === undefined) return 0;
    if (rssi >= -55) return 4;
    if (rssi >= -67) return 3;
    if (rssi >= -78) return 2;
    return 1;
}

export function ConnectScreen({
    client,
    suppressAutoConnect,
    onConnectedTransition,
    onDemo,
}: Props) {
    const isNative = client.isNative;
    const [devices, setDevices] = useState<DiscoveredDevice[]>([]);
    const [bondedNames, setBondedNames] = useState<string[]>([]);
    const [scanning, setScanning] = useState(false);
    const [connectingId, setConnectingId] = useState<string | null>(null);
    const [justConnectedName, setJustConnectedName] = useState<string | null>(null);
    const [autoTarget, setAutoTarget] = useState<DiscoveredDevice | null>(null);
    const [autoCancelled, setAutoCancelled] = useState(suppressAutoConnect);
    const [error, setError] = useState<string | null>(null);

    const mounted = useRef(true);
    const autoTimer = useRef<number | null>(null);
    const autoStarted = useRef(false);

    const clearAutoTimer = () => {
        if (autoTimer.current !== null) {
            window.clearTimeout(autoTimer.current);
            autoTimer.current = null;
        }
    };

    const isBondedMatch = (name: string, bonded: string[]) => {
        const lower = name.trim().toLowerCase();
        if (!lower) return false;
        return bonded.some((b) => b === lower || b.includes(lower) || lower.includes(b));
    };

    const scheduleAutoConnect = (dev: DiscoveredDevice) => {
        if (autoStarted.current || autoCancelled || suppressAutoConnect || !mounted.current) return;
        autoStarted.current = true;
        setAutoTarget(dev);
        clearAutoTimer();
        autoTimer.current = window.setTimeout(() => {
            if (mounted.current) {
                void performConnect(dev);
            }
        }, 2200);
    };

    const cancelAutoConnect = () => {
        clearAutoTimer();
        setAutoTarget(null);
        setAutoCancelled(true);
    };

    const performConnect = async (dev: DiscoveredDevice) => {
        clearAutoTimer();
        setAutoTarget(null);
        setError(null);
        setConnectingId(dev.id);
        try {
            await client.connectDevice(dev);
            if (!mounted.current) return;
            setJustConnectedName(dev.name || "Volti");
            window.setTimeout(() => {
                if (mounted.current) onConnectedTransition();
            }, 420);
        } catch (err) {
            if (mounted.current) {
                setConnectingId(null);
                setError(err instanceof Error ? err.message : String(err));
            }
        }
    };

    const startScan = async (bondedOverride?: string[]) => {
        setError(null);
        setDevices([]);
        setScanning(true);
        const lastSaved = client.getLastSavedDevice();
        const bonded = bondedOverride ?? bondedNames;
        try {
            await client.startNativeScan((dev) => {
                if (!mounted.current) return;
                setDevices((prev) => {
                    const idx = prev.findIndex((d) => d.id === dev.id);
                    if (idx === -1) return [...prev, dev];
                    const next = prev.slice();
                    next[idx] = { ...prev[idx], ...dev };
                    return next;
                });
                const matchesSaved = lastSaved && dev.id === lastSaved.id;
                const matchesBonded = isBondedMatch(dev.name, bonded);
                if (matchesSaved || matchesBonded) {
                    scheduleAutoConnect(dev);
                }
            });
        } catch (err) {
            if (mounted.current) {
                setScanning(false);
                setError(err instanceof Error ? err.message : String(err));
            }
        }
    };

    useEffect(() => {
        mounted.current = true;
        if (isNative) {
            void (async () => {
                const bonded = await client.getBondedDeviceNames();
                if (!mounted.current) return;
                setBondedNames(bonded);
                await startScan(bonded);
            })();
        } else {
            void (async () => {
                const known = await client.getKnownWebDevices();
                if (!mounted.current) return;
                setDevices(known);
                const match = known.find((d) => d.name.toLowerCase().includes("volti")) ?? known[0];
                if (match) {
                    scheduleAutoConnect(match);
                }
            })();
        }

        return () => {
            mounted.current = false;
            clearAutoTimer();
            void client.stopNativeScan();
        };
    }, []);

    const searchWeb = async () => {
        cancelAutoConnect();
        setError(null);
        setConnectingId("web-search");
        try {
            await client.connectWeb();
            if (!mounted.current) return;
            setJustConnectedName("Volti");
            window.setTimeout(() => {
                if (mounted.current) onConnectedTransition();
            }, 420);
        } catch (err) {
            if (mounted.current) {
                setConnectingId(null);
                setError(err instanceof Error ? err.message : String(err));
            }
        }
    };

    return (
        <div class={`connect-screen ${justConnectedName ? "is-leaving" : ""}`}>
            <div class="connect-hero">
                <div class={`radar-logo ${justConnectedName ? "connected" : scanning || autoTarget ? "scanning" : ""}`}>
                    <span class="radar-ring r1" />
                    <span class="radar-ring r2" />
                    <span class="radar-ring r3" />
                    <div class="radar-core">
                        {justConnectedName ? (
                            <svg viewBox="0 0 24 24" class="check-svg" aria-hidden="true">
                                <path d="M5 13l4 4L19 7" fill="none" stroke="currentColor" strokeWidth="2.8" strokeLinecap="round" strokeLinejoin="round" />
                            </svg>
                        ) : (
                            <img src="./logo.png" alt="Volti" class="volti-logo-img" />
                        )}
                    </div>
                </div>

                <span class="brand-kicker">VOLTI ACOUSTICS</span>
                <h1>{justConnectedName ? `Connecté à ${justConnectedName}` : "Connexion Bluetooth"}</h1>
                <p class="connect-subtitle">
                    {justConnectedName
                        ? "Ouverture de l'espace Son & EQ…"
                        : isNative
                            ? "Sélectionnez votre enceinte Volti ci-dessous pour configurer le DSP."
                            : "Choisissez une enceinte connue ou lancez la recherche Bluetooth."}
                </p>
            </div>

            {/* Carte d'auto-connexion annulable */}
            {autoTarget && !justConnectedName && (
                <section class="auto-connect-card" aria-live="polite">
                    <div class="auto-connect-top">
                        <div>
                            <span class="section-eyebrow">APPAREIL APPAIRÉ DÉTECTÉ</span>
                            <strong>Connexion automatique à {autoTarget.name}…</strong>
                        </div>
                    </div>
                    <div class="auto-progress-track">
                        <div class="auto-progress-bar" />
                    </div>
                    <div class="auto-connect-actions">
                        <button class="connect-btn" onClick={() => performConnect(autoTarget)}>
                            Connecter maintenant
                        </button>
                        <button class="ghost-btn" onClick={cancelAutoConnect}>
                            Annuler (autre enceinte)
                        </button>
                    </div>
                </section>
            )}

            {/* Liste des enceintes découvertes */}
            {!justConnectedName && (
                <section class="card connect-list-card">
                    <div class="card-head">
                        <div>
                            <span class="section-eyebrow">PÉRIPHÉRIQUES BLE</span>
                            <h2>{isNative ? "Enceintes à proximité" : "Enceintes disponibles"}</h2>
                        </div>
                        {isNative && (
                            <button
                                class="ghost-btn small"
                                disabled={connectingId !== null}
                                onClick={() => {
                                    cancelAutoConnect();
                                    void startScan();
                                }}
                            >
                                Actualiser
                            </button>
                        )}
                    </div>

                    {isNative && (
                        <div class="scan-status">
                            <span class={`scan-pulse ${scanning ? "on" : ""}`} />
                            <span>{scanning ? "Scan Bluetooth actif…" : "Scan en pause."}</span>
                        </div>
                    )}

                    <div class="device-list">
                        {devices.length === 0 && (
                            <p class="empty-note">
                                {isNative
                                    ? scanning
                                        ? "Recherche des enceintes Volti allumées à proximité…"
                                        : "Aucune enceinte détectée. Vérifiez que le Bluetooth et l'enceinte sont allumés."
                                    : "Aucune enceinte pré-autorisée sur ce navigateur pour le moment."}
                            </p>
                        )}

                        {devices.map((d, idx) => {
                            const paired = isBondedMatch(d.name, bondedNames);
                            const isBusy = connectingId === d.id;
                            return (
                                <button
                                    key={d.id}
                                    class={`device-row anim-item ${isBusy ? "busy" : ""}`}
                                    style={{ animationDelay: `${Math.min(idx, 6) * 55}ms` }}
                                    disabled={connectingId !== null}
                                    onClick={() => {
                                        cancelAutoConnect();
                                        void performConnect(d);
                                    }}
                                >
                                    <span class="device-name">
                                        <span class="device-title-row">
                                            <strong>{d.name}</strong>
                                            {paired && <span class="paired-pill">Appairé audio</span>}
                                        </span>
                                        <small>{d.source === "native" ? d.id : "Reconnexion directe"}</small>
                                    </span>
                                    {d.source === "native" && (
                                        <span class="rssi-bars" aria-label={`Signal ${d.rssi ?? "?"} dBm`}>
                                            {[1, 2, 3, 4].map((n) => (
                                                <i
                                                    key={n}
                                                    class={n <= rssiBars(d.rssi) ? "lit" : ""}
                                                    style={{ height: `${4 + n * 4}px` }}
                                                />
                                            ))}
                                        </span>
                                    )}
                                    <span class="device-cta">{isBusy ? "Connexion…" : "Connecter"}</span>
                                </button>
                            );
                        })}
                    </div>

                    {!isNative && (
                        <>
                            <div class="modal-actions">
                                <button class="connect-btn wide" onClick={searchWeb} disabled={connectingId !== null}>
                                    {connectingId === "web-search" ? "Recherche…" : "Rechercher une enceinte Volti"}
                                </button>
                            </div>
                            <p class="empty-note">
                                Sur navigateur, Chrome affiche sa fenêtre de sécurité au premier appairage. Dans l'APK Android,
                                les enceintes apparaissent directement dans cette liste.
                            </p>
                        </>
                    )}

                    {error && <p class="modal-error">{error}</p>}
                </section>
            )}

            {!justConnectedName && (
                <div class="connect-footer">
                    <button
                        class="ghost-btn"
                        onClick={() => {
                            cancelAutoConnect();
                            onDemo();
                        }}
                    >
                        Ouvrir en mode Démo
                    </button>
                </div>
            )}
        </div>
    );
}
