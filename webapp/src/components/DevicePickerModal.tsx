import { useEffect, useRef, useState } from "preact/hooks";
import { DiscoveredDevice, VoltiBleClient } from "../ble/voltiBle";

interface Props {
    client: VoltiBleClient;
    onClose: () => void;
    onDemo: () => void;
}

function rssiBars(rssi?: number): number {
    if (rssi === undefined) return 0;
    if (rssi >= -55) return 4;
    if (rssi >= -67) return 3;
    if (rssi >= -78) return 2;
    return 1;
}

export function DevicePickerModal({ client, onClose, onDemo }: Props) {
    const isNative = client.isNative;
    const [devices, setDevices] = useState<DiscoveredDevice[]>([]);
    const [scanning, setScanning] = useState(false);
    const [connectingId, setConnectingId] = useState<string | null>(null);
    const [error, setError] = useState<string | null>(null);
    const mounted = useRef(true);

    const upsert = (dev: DiscoveredDevice) => {
        if (!mounted.current) return;
        setDevices((prev) => {
            const idx = prev.findIndex((d) => d.id === dev.id);
            if (idx === -1) return [...prev, dev];
            const next = prev.slice();
            next[idx] = { ...prev[idx], ...dev };
            return next;
        });
    };

    const startScan = async () => {
        setError(null);
        setDevices([]);
        setScanning(true);
        try {
            await client.startNativeScan(upsert);
        } catch (err) {
            setScanning(false);
            setError(err instanceof Error ? err.message : String(err));
        }
    };

    const loadKnownWeb = async () => {
        const known = await client.getKnownWebDevices();
        if (mounted.current) setDevices(known);
    };

    useEffect(() => {
        mounted.current = true;
        if (isNative) {
            void startScan();
        } else {
            void loadKnownWeb();
        }
        const onKey = (e: KeyboardEvent) => {
            if (e.key === "Escape") onClose();
        };
        window.addEventListener("keydown", onKey);
        return () => {
            mounted.current = false;
            window.removeEventListener("keydown", onKey);
            void client.stopNativeScan();
        };
    }, []);

    const connect = async (dev: DiscoveredDevice) => {
        setError(null);
        setConnectingId(dev.id);
        try {
            await client.connectDevice(dev);
            onClose();
        } catch (err) {
            if (mounted.current) {
                setConnectingId(null);
                setError(err instanceof Error ? err.message : String(err));
            }
        }
    };

    const searchWeb = async () => {
        setError(null);
        setConnectingId("web-search");
        try {
            await client.connectWeb();
            onClose();
        } catch (err) {
            if (mounted.current) {
                setConnectingId(null);
                setError(err instanceof Error ? err.message : String(err));
            }
        }
    };

    return (
        <div class="modal-backdrop" onClick={onClose}>
            <div
                class="device-modal"
                role="dialog"
                aria-modal="true"
                aria-label="Choisir une enceinte"
                onClick={(e) => e.stopPropagation()}
            >
                <div class="modal-grabber" />
                <div class="modal-head">
                    <div>
                        <span class="section-eyebrow">BLUETOOTH</span>
                        <h2>Choisir une enceinte</h2>
                    </div>
                    <button class="ghost-btn small" onClick={onClose}>
                        Fermer
                    </button>
                </div>

                {isNative ? (
                    <>
                        <div class="scan-status">
                            <span class={`scan-pulse ${scanning ? "on" : ""}`} />
                            <span>
                                {scanning ? "Recherche des enceintes Volti à proximité…" : "Recherche terminée."}
                            </span>
                        </div>

                        <div class="device-list">
                            {devices.length === 0 && (
                                <p class="empty-note">
                                    {scanning
                                        ? "Aucune enceinte détectée pour l'instant. Vérifiez qu'elle est allumée."
                                        : "Aucune enceinte trouvée."}
                                </p>
                            )}
                            {devices.map((d) => (
                                <button
                                    key={d.id}
                                    class="device-row"
                                    disabled={connectingId !== null}
                                    onClick={() => connect(d)}
                                >
                                    <span class="device-name">
                                        <strong>{d.name}</strong>
                                        <small>{d.id}</small>
                                    </span>
                                    <span class="rssi-bars" aria-label={`Signal ${d.rssi ?? "?"} dBm`}>
                                        {[1, 2, 3, 4].map((n) => (
                                            <i key={n} class={n <= rssiBars(d.rssi) ? "lit" : ""} style={{ height: `${4 + n * 4}px` }} />
                                        ))}
                                    </span>
                                    <span class="device-cta">{connectingId === d.id ? "Connexion…" : "Connecter"}</span>
                                </button>
                            ))}
                        </div>

                        <div class="modal-actions">
                            <button class="ghost-btn" onClick={startScan} disabled={connectingId !== null}>
                                Relancer la recherche
                            </button>
                        </div>
                    </>
                ) : (
                    <>
                        {devices.length > 0 && (
                            <>
                                <span class="list-title">Enceintes déjà associées</span>
                                <div class="device-list">
                                    {devices.map((d) => (
                                        <button
                                            key={d.id}
                                            class="device-row"
                                            disabled={connectingId !== null}
                                            onClick={() => connect(d)}
                                        >
                                            <span class="device-name">
                                                <strong>{d.name}</strong>
                                                <small>Reconnexion directe</small>
                                            </span>
                                            <span class="device-cta">
                                                {connectingId === d.id ? "Connexion…" : "Connecter"}
                                            </span>
                                        </button>
                                    ))}
                                </div>
                            </>
                        )}

                        <div class="modal-actions">
                            <button class="connect-btn wide" onClick={searchWeb} disabled={connectingId !== null}>
                                {connectingId === "web-search" ? "Recherche…" : "Rechercher une enceinte Volti"}
                            </button>
                        </div>
                        <p class="empty-note">
                            Le navigateur affiche sa propre fenêtre d'appairage (sécurité Web Bluetooth). L'application Android
                            Volti scanne directement dans cette interface, sans fenêtre système.
                        </p>
                    </>
                )}

                {error && <p class="modal-error">{error}</p>}

                <div class="modal-footer">
                    <button
                        class="ghost-btn small"
                        onClick={() => {
                            onDemo();
                            onClose();
                        }}
                    >
                        Essayer le mode Démo
                    </button>
                </div>
            </div>
        </div>
    );
}
