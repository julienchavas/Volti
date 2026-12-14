import { useEffect, useRef, useState } from "preact/hooks";
import { DiscoveredDevice, VoltiBleClient } from "../ble/voltiBle";
import { DialScale } from "../components/VolumeDial";
import { Icon } from "../ui/icons";

interface Props {
    client: VoltiBleClient;
    autoConnect: boolean;
    onDemo: () => void;
}

const AUTO_DELAY_MS = 2200;

function Signal({ rssi }: { rssi?: number }) {
    const lvl = rssi === undefined ? 0 : rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : 1;
    return (
        <span class="signal" aria-label={`Signal ${lvl}/4`}>
            {[1, 2, 3, 4].map((i) => (
                <i key={i} class={i <= lvl ? "on" : ""} style={{ height: `${i * 3 + 3}px` }} />
            ))}
        </span>
    );
}

/** Écran d'accueil : recherche, reconnexion automatique annulable, mode démo. */
export function ConnectScreen({ client, autoConnect, onDemo }: Props) {
    const native = client.isNative;
    const [devices, setDevices] = useState<DiscoveredDevice[]>([]);
    const [bonded, setBonded] = useState<string[]>([]);
    const [scanning, setScanning] = useState(false);
    const [busyId, setBusyId] = useState<string | null>(null);
    const [auto, setAuto] = useState<DiscoveredDevice | null>(null);
    const [error, setError] = useState<string | null>(null);
    const mounted = useRef(true);
    const timer = useRef<number | null>(null);
    const autoDone = useRef(!autoConnect);

    const clearTimer = () => {
        if (timer.current !== null) window.clearTimeout(timer.current);
        timer.current = null;
    };

    const connect = async (dev: DiscoveredDevice) => {
        clearTimer();
        setAuto(null);
        setError(null);
        setBusyId(dev.id);
        try {
            await client.connectDevice(dev);
        } catch (err) {
            if (!mounted.current) return;
            setBusyId(null);
            setError(err instanceof Error ? err.message : String(err));
        }
    };

    const scheduleAuto = (dev: DiscoveredDevice) => {
        if (autoDone.current || !mounted.current) return;
        autoDone.current = true;
        setAuto(dev);
        timer.current = window.setTimeout(() => mounted.current && void connect(dev), AUTO_DELAY_MS);
    };

    const isBonded = (name: string, list: string[]) => {
        const n = name.trim().toLowerCase();
        return n.length > 0 && list.some((b) => b === n || b.includes(n) || n.includes(b));
    };

    const scan = async (bondedList: string[]) => {
        setError(null);
        setDevices([]);
        setScanning(true);
        const last = client.getLastSavedDevice();
        try {
            await client.startNativeScan((dev) => {
                if (!mounted.current) return;
                setDevices((prev) => {
                    const i = prev.findIndex((d) => d.id === dev.id);
                    if (i < 0) return [...prev, dev];
                    const next = prev.slice();
                    next[i] = { ...prev[i], ...dev };
                    return next;
                });
                if ((last && last.id === dev.id) || isBonded(dev.name, bondedList)) scheduleAuto(dev);
            });
            window.setTimeout(() => {
                if (!mounted.current) return;
                void client.stopNativeScan();
                setScanning(false);
            }, 15000);
        } catch (err) {
            if (!mounted.current) return;
            setScanning(false);
            setError(err instanceof Error ? err.message : String(err));
        }
    };

    useEffect(() => {
        mounted.current = true;
        void (async () => {
            if (native) {
                const b = await client.getBondedDeviceNames();
                if (!mounted.current) return;
                setBonded(b);
                await scan(b);
            } else {
                const known = await client.getKnownWebDevices();
                if (!mounted.current) return;
                setDevices(known);
                const match = known.find((d) => d.name.toLowerCase().includes("volti")) ?? known[0];
                if (match) scheduleAuto(match);
            }
        })();
        return () => {
            mounted.current = false;
            clearTimer();
            void client.stopNativeScan();
        };
    }, []);

    const searchWeb = async () => {
        clearTimer();
        setAuto(null);
        setError(null);
        setBusyId("web");
        try {
            await client.connectWeb();
        } catch (err) {
            if (!mounted.current) return;
            setBusyId(null);
            const msg = err instanceof Error ? err.message : String(err);
            if (!/cancel/i.test(msg)) setError(msg);
        }
    };

    return (
        <div class="connect">
            <div class="connect-top">
                <Icon name="logo" size={28} class="connect-logo" />
                <span class="wordmark">VOLTI</span>
            </div>

            <div class="connect-hero">
                <div class={`scan-dial ${scanning || auto || busyId ? "active" : ""}`}>
                    <svg viewBox="0 0 220 220" class="scan-scale" aria-hidden="true">
                        <DialScale value={-1} /* aucune graduation allumée */ />
                    </svg>
                    <Icon name="speaker" size={56} />
                </div>
                <h1>{busyId ? "Connexion…" : "Votre enceinte"}</h1>
                <p>
                    {busyId
                        ? "Quelques secondes, l'enceinte se prépare."
                        : native
                          ? "Allumez l'enceinte à proximité du téléphone."
                          : "Choisissez une enceinte déjà autorisée ou lancez une recherche."}
                </p>
            </div>

            {auto && !busyId && (
                <div class="auto-card" aria-live="polite">
                    <div>
                        <span class="auto-label">Reconnexion à</span>
                        <strong>{auto.name}</strong>
                    </div>
                    <button
                        class="text-btn"
                        onClick={() => {
                            clearTimer();
                            setAuto(null);
                        }}
                    >
                        Annuler
                    </button>
                    <span class="auto-progress" style={{ animationDuration: `${AUTO_DELAY_MS}ms` }} />
                </div>
            )}

            <div class="device-list">
                {devices.map((d) => (
                    <button key={d.id} class="device" disabled={busyId !== null} onClick={() => void connect(d)}>
                        <span class="device-icon">
                            <Icon name="speaker" size={20} />
                        </span>
                        <span class="device-text">
                            <strong>{d.name}</strong>
                            <small>
                                {busyId === d.id
                                    ? "Connexion…"
                                    : isBonded(d.name, bonded)
                                      ? "Appairée pour l'audio"
                                      : d.source === "web-known"
                                        ? "Déjà autorisée"
                                        : "À proximité"}
                            </small>
                        </span>
                        {d.rssi !== undefined ? <Signal rssi={d.rssi} /> : <Icon name="chevronRight" size={18} />}
                    </button>
                ))}
                {native && devices.length === 0 && (
                    <p class="device-empty">{scanning ? "Recherche en cours…" : "Aucune enceinte trouvée."}</p>
                )}
            </div>

            {error && <p class="connect-error">{error}</p>}

            <div class="connect-actions">
                {native ? (
                    <button class="primary-btn" disabled={scanning || busyId !== null} onClick={() => void scan(bonded)}>
                        <Icon name="search" size={18} />
                        {scanning ? "Recherche…" : "Rechercher à nouveau"}
                    </button>
                ) : (
                    <button class="primary-btn" disabled={busyId !== null} onClick={() => void searchWeb()}>
                        <Icon name="bluetooth" size={18} />
                        Rechercher une enceinte
                    </button>
                )}
                <button class="text-btn" onClick={onDemo}>
                    Découvrir l'application sans enceinte
                </button>
            </div>
        </div>
    );
}
