import { BleClient, ScanResult } from "@capacitor-community/bluetooth-le";
import { Capacitor } from "@capacitor/core";
import {
    BLE_UUIDS,
    CommandReply,
    DEFAULT_PEQ15_BANDS,
    decodeMediaWire,
    EMPTY_MEDIA,
    EqMode,
    MediaCommand,
    MediaTrackInfo,
    MediaWire,
    MeterListener,
    PeqBand,
    PeqFilterType,
    SyncState,
    VoltiState,
} from "../types/volti";
import { decodeState } from "./state";
import { LIGHT_UUIDS } from "../lights/lights";
import { OTA_UUID } from "../update/updates";
import { BATTERY_UUID } from "../battery/battery";

export type StateListener = (partial: Partial<VoltiState>) => void;
export type ConnectionListener = (connected: boolean, deviceName?: string) => void;
export type LogListener = (line: string) => void;
export type MediaListener = (media: MediaTrackInfo) => void;
export type ReplyListener = (reply: CommandReply) => void;
export type SyncListener = (state: SyncState) => void;
/** JSON brut LED / DMX ; `null` = caractéristique absente (ancien firmware). */
export type LightKind = "led" | "dmx";
export type LightListener = (kind: LightKind, data: unknown | null) => void;
/** JSON brut CHAR_OTA ; `null` = firmware sans mise à jour BLE. */
export type OtaListener = (data: unknown | null) => void;
/** JSON brut CHAR_BAT ; `null` = firmware sans suivi de batterie. */
export type BatteryListener = (data: unknown | null) => void;

/** Délai au-delà duquel une commande non acquittée passe en "non confirmé". */
const ACK_STALE_MS = 2500;
// La file de commandes du firmware en garde 8 : au-delà il les jette ("ERR busy").
const CMD_WINDOW = 6;

interface QueuedCommand {
    cmd: string;
    fromConsole: boolean;
}

export interface DiscoveredDevice {
    id: string;
    name: string;
    rssi?: number;
    source: "native" | "web-known";
    rawWebDevice?: BluetoothDevice;
}

const LAST_DEVICE_KEY = "volti_last_ble_device_v1";

interface LastDevice {
    id: string;
    name: string;
}

function loadLastDevice(): LastDevice | null {
    try {
        const raw = localStorage.getItem(LAST_DEVICE_KEY);
        return raw ? (JSON.parse(raw) as LastDevice) : null;
    } catch {
        return null;
    }
}

function saveLastDevice(dev: LastDevice): void {
    try {
        localStorage.setItem(LAST_DEVICE_KEY, JSON.stringify(dev));
    } catch {
        /* stockage indisponible */
    }
}

export class VoltiBleClient {
    // Transport Web Bluetooth
    private device: BluetoothDevice | null = null;
    private cmdChar: BluetoothRemoteGATTCharacteristic | null = null;
    private stateChar: BluetoothRemoteGATTCharacteristic | null = null;
    private mediaChar: BluetoothRemoteGATTCharacteristic | null = null;
    private replyChar: BluetoothRemoteGATTCharacteristic | null = null;
    private lightChars: Partial<Record<LightKind, BluetoothRemoteGATTCharacteristic>> = {};
    private onLight: LightListener | null = null;
    private otaChar: BluetoothRemoteGATTCharacteristic | null = null;
    private onOta: OtaListener | null = null;
    private batteryChar: BluetoothRemoteGATTCharacteristic | null = null;
    private onBattery: BatteryListener | null = null;
    private onMedia: MediaListener | null = null;
    private onReply: ReplyListener | null = null;
    private onSync: SyncListener | null = null;

    // Acquittements (caractéristique REPLY) : "#<id> <cmd>" -> "<ack>,<id>,<ok>,<part>,<count>\n<texte>"
    private replySupported = false;
    private nextCmdId = 1;
    private lastSentId = 0;
    private lastAckId = 0;
    private consoleIds = new Set<number>();
    private replyParts = new Map<number, { count: number; parts: (Uint8Array | undefined)[] }>();
    private staleTimer: number | null = null;
    private syncState: SyncState = "unsupported";

    // Transport natif (Capacitor)
    private nativeId: string | null = null;
    private nativeReady = false;
    private nativeInitialized = false;
    private scanning = false;

    private readonly encoder = new TextEncoder();
    private readonly decoder = new TextDecoder();

    private discreteQueue: QueuedCommand[] = [];
    private coalescedMap = new Map<string, string>();
    private throttleTimers = new Map<string, number>();
    private flushing = false;

    private onState: StateListener;
    private onConnection: ConnectionListener;
    private onLog: LogListener;

    constructor(onState: StateListener, onConnection: ConnectionListener, onLog: LogListener) {
        this.onState = onState;
        this.onConnection = onConnection;
        this.onLog = onLog;
    }

    /** Abonnement aux infos AVRCP (titre/artiste/statut). Optionnel : un ancien firmware n'a pas MEDIA. */
    setMediaListener(listener: MediaListener | null): void {
        this.onMedia = listener;
    }

    /** Bandeau LED et DMX512 (caractéristiques optionnelles). */
    setLightListener(listener: LightListener | null): void {
        this.onLight = listener;
    }

    /** Identité firmware & progression OTA (caractéristique optionnelle). */
    setOtaListener(listener: OtaListener | null): void {
        this.onOta = listener;
    }

    /** Tension, charge et réglages de la batterie (caractéristique optionnelle). */
    setBatteryListener(listener: BatteryListener | null): void {
        this.onBattery = listener;
    }

    /** Réponses du firmware (erreurs, sorties console). */
    setReplyListener(listener: ReplyListener | null): void {
        this.onReply = listener;
    }

    /** État "synchronisé / en cours / non confirmé" des commandes envoyées. */
    setSyncListener(listener: SyncListener | null): void {
        this.onSync = listener;
        listener?.(this.syncState);
    }

    /** Envoie une commande de transport AVRCP au téléphone source (via l'enceinte). */
    mediaCommand(cmd: MediaCommand): void {
        this.sendCommand(`media ${cmd}`);
    }

    get isNative(): boolean {
        return Capacitor.isNativePlatform();
    }

    get isSupported(): boolean {
        return this.isNative || (typeof navigator !== "undefined" && "bluetooth" in navigator);
    }

    get isConnected(): boolean {
        if (this.isNative) return this.nativeReady && this.nativeId !== null;
        return Boolean(this.device?.gatt?.connected && this.cmdChar && this.stateChar);
    }

    private get canWrite(): boolean {
        return this.isNative ? this.nativeReady : this.cmdChar !== null;
    }

    getLastSavedDevice(): { id: string; name: string } | null {
        return loadLastDevice();
    }

    async getBondedDeviceNames(): Promise<string[]> {
        if (!this.isNative) return [];
        try {
            await this.ensureNativeInit();
            const bonded = await BleClient.getBondedDevices();
            return bonded
                .map((d) => (d.name || "").trim().toLowerCase())
                .filter((n) => n.length > 0);
        } catch {
            return [];
        }
    }

    // ------------------------------------------------------------------
    // Transport natif Android / iOS (scan intégré, sans pop-up système)
    // ------------------------------------------------------------------

    private async ensureNativeInit(): Promise<void> {
        if (this.nativeInitialized) return;
        await BleClient.initialize({ androidNeverForLocation: true });
        this.nativeInitialized = true;
    }

    async startNativeScan(onDevice: (dev: DiscoveredDevice) => void): Promise<void> {
        await this.ensureNativeInit();
        if (this.scanning) await this.stopNativeScan();
        this.scanning = true;
        await BleClient.requestLEScan({ services: [BLE_UUIDS.SERVICE] }, (res: ScanResult) => {
            onDevice({
                id: res.device.deviceId,
                name: res.localName || res.device.name || "Volti",
                rssi: res.rssi,
                source: "native",
            });
        });
    }

    async stopNativeScan(): Promise<void> {
        if (!this.scanning) return;
        this.scanning = false;
        try {
            await BleClient.stopLEScan();
        } catch {
            /* déjà arrêté */
        }
    }

    async connectNative(deviceId: string, name?: string): Promise<void> {
        await this.ensureNativeInit();
        await this.stopNativeScan();
        this.onLog(`Connexion à ${name || deviceId}...`);

        await BleClient.connect(deviceId, () => this.handleDisconnect());
        // Android garde en cache la table GATT de l'enceinte (appairée en audio) : sans ce rafraîchissement,
        // les caractéristiques ajoutées par un firmware plus récent (MEDIA, LED, DMX…) restent invisibles.
        await BleClient.discoverServices(deviceId);
        this.nativeId = deviceId;

        await BleClient.startNotifications(deviceId, BLE_UUIDS.SERVICE, BLE_UUIDS.STATE, (dv) =>
            this.handleRaw(this.decoder.decode(dv))
        );

        try {
            await BleClient.startNotifications(deviceId, BLE_UUIDS.SERVICE, BLE_UUIDS.MEDIA, (dv) =>
                this.handleMediaRaw(this.decoder.decode(dv))
            );
        } catch {
            this.onLog("Contrôle média AVRCP indisponible (firmware sans caractéristique MEDIA).");
        }

        try {
            await BleClient.startNotifications(deviceId, BLE_UUIDS.SERVICE, BLE_UUIDS.REPLY, (dv) =>
                this.handleReplyBytes(new Uint8Array(dv.buffer, dv.byteOffset, dv.byteLength))
            );
            this.enableReplies();
        } catch {
            this.disableReplies();
        }

        for (const kind of ["led", "dmx"] as LightKind[]) {
            try {
                await BleClient.startNotifications(deviceId, BLE_UUIDS.SERVICE, LIGHT_UUIDS[kind === "led" ? "LED" : "DMX"], (dv) =>
                    this.handleLightRaw(kind, this.decoder.decode(dv))
                );
            } catch {
                /* firmware sans éclairage : signalé par refreshLights() */
            }
        }

        try {
            await BleClient.startNotifications(deviceId, BLE_UUIDS.SERVICE, OTA_UUID, (dv) =>
                this.handleOtaRaw(this.decoder.decode(dv))
            );
        } catch {
            /* firmware sans OTA : signalé par refreshOta() */
        }

        try {
            await BleClient.startNotifications(deviceId, BLE_UUIDS.SERVICE, BATTERY_UUID, (dv) =>
                this.handleBatteryRaw(this.decoder.decode(dv))
            );
        } catch {
            /* firmware sans batterie : signalé par refreshBattery() */
        }

        this.nativeReady = true;
        await this.refreshState();
        await this.refreshMedia();
        await this.refreshLights();
        await this.refreshOta();
        await this.refreshBattery();
        const finalName = name || "Volti";
        saveLastDevice({ id: deviceId, name: finalName });
        this.onConnection(true, finalName);
        this.onLog(`Connecté à ${finalName}.`);
    }

    // ------------------------------------------------------------------
    // Transport Web Bluetooth (PWA / navigateur)
    // ------------------------------------------------------------------

    async getKnownWebDevices(): Promise<DiscoveredDevice[]> {
        if (this.isNative || typeof navigator === "undefined" || !navigator.bluetooth?.getDevices) {
            return [];
        }
        try {
            const devices = await navigator.bluetooth.getDevices();
            return devices.map((d) => ({
                id: d.id,
                name: d.name || "Volti",
                source: "web-known" as const,
                rawWebDevice: d,
            }));
        } catch {
            return [];
        }
    }

    async connectWeb(existingDevice?: BluetoothDevice): Promise<void> {
        if (!(typeof navigator !== "undefined" && "bluetooth" in navigator)) {
            throw new Error("Web Bluetooth non supporté (utilisez Chrome ou Edge, ou l'application Android).");
        }
        this.onLog("Recherche du périphérique BLE Volti...");
        const dev =
            existingDevice ??
            (await navigator.bluetooth.requestDevice({
                filters: [{ services: [BLE_UUIDS.SERVICE] }],
                optionalServices: [BLE_UUIDS.SERVICE],
            }));

        this.device = dev;
        dev.removeEventListener("gattserverdisconnected", this.handleDisconnect);
        dev.addEventListener("gattserverdisconnected", this.handleDisconnect);

        const server = await dev.gatt!.connect();
        const service = await server.getPrimaryService(BLE_UUIDS.SERVICE);
        this.cmdChar = await service.getCharacteristic(BLE_UUIDS.CMD);
        this.stateChar = await service.getCharacteristic(BLE_UUIDS.STATE);

        await this.stateChar.startNotifications();
        this.stateChar.addEventListener("characteristicvaluechanged", this.handleWebNotification);

        try {
            this.mediaChar = await service.getCharacteristic(BLE_UUIDS.MEDIA);
            await this.mediaChar.startNotifications();
            this.mediaChar.addEventListener("characteristicvaluechanged", this.handleWebMediaNotification);
        } catch {
            this.mediaChar = null;
            this.onLog("Contrôle média AVRCP indisponible (firmware sans caractéristique MEDIA).");
        }

        try {
            this.replyChar = await service.getCharacteristic(BLE_UUIDS.REPLY);
            await this.replyChar.startNotifications();
            this.replyChar.addEventListener("characteristicvaluechanged", this.handleWebReplyNotification);
            this.enableReplies();
        } catch {
            this.replyChar = null;
            this.disableReplies();
        }

        for (const kind of ["led", "dmx"] as LightKind[]) {
            try {
                const ch = await service.getCharacteristic(LIGHT_UUIDS[kind === "led" ? "LED" : "DMX"]);
                await ch.startNotifications();
                ch.addEventListener("characteristicvaluechanged", (ev: Event) => {
                    const v = (ev.target as BluetoothRemoteGATTCharacteristic).value;
                    if (v) this.handleLightRaw(kind, this.decoder.decode(v));
                });
                this.lightChars[kind] = ch;
            } catch {
                delete this.lightChars[kind];
            }
        }

        try {
            const ch = await service.getCharacteristic(OTA_UUID);
            await ch.startNotifications();
            ch.addEventListener("characteristicvaluechanged", (ev: Event) => {
                const v = (ev.target as BluetoothRemoteGATTCharacteristic).value;
                if (v) this.handleOtaRaw(this.decoder.decode(v));
            });
            this.otaChar = ch;
        } catch {
            this.otaChar = null;
        }

        try {
            const ch = await service.getCharacteristic(BATTERY_UUID);
            await ch.startNotifications();
            ch.addEventListener("characteristicvaluechanged", (ev: Event) => {
                const v = (ev.target as BluetoothRemoteGATTCharacteristic).value;
                if (v) this.handleBatteryRaw(this.decoder.decode(v));
            });
            this.batteryChar = ch;
        } catch {
            this.batteryChar = null;
        }

        await this.refreshState();
        await this.refreshMedia();
        await this.refreshLights();
        await this.refreshOta();
        await this.refreshBattery();
        this.onConnection(true, dev.name || "Volti");
        this.onLog(`Connecté à ${dev.name || "Volti"}.`);
    }

    // ------------------------------------------------------------------
    // API commune
    // ------------------------------------------------------------------

    async connectDevice(dev: DiscoveredDevice): Promise<void> {
        if (dev.source === "native") {
            await this.connectNative(dev.id, dev.name);
        } else {
            await this.connectWeb(dev.rawWebDevice);
        }
    }

    /** Reconnexion silencieuse (sans aucun pop-up) vers la dernière enceinte connue. */
    async tryAutoReconnect(): Promise<boolean> {
        try {
            if (this.isNative) {
                const last = loadLastDevice();
                if (!last) return false;
                await this.connectNative(last.id, last.name);
                return true;
            }
            const known = await this.getKnownWebDevices();
            const match = known.find((d) => d.name.toLowerCase().includes("volti")) ?? known[0];
            if (!match) return false;
            await this.connectWeb(match.rawWebDevice);
            return true;
        } catch {
            return false;
        }
    }

    disconnect(): void {
        if (this.isNative) {
            const id = this.nativeId;
            if (id) {
                void BleClient.disconnect(id).catch(() => { });
            }
            this.handleDisconnect();
            return;
        }
        if (this.device?.gatt?.connected) {
            this.device.gatt.disconnect();
        } else {
            this.handleDisconnect();
        }
    }

    private handleDisconnect = (): void => {
        const wasConnected = this.nativeReady || this.cmdChar !== null;
        this.cmdChar = null;
        this.stateChar = null;
        this.mediaChar = null;
        this.replyChar = null;
        this.lightChars = {};
        this.otaChar = null;
        this.batteryChar = null;
        this.meterChar = null;
        this.meterHandler = null;
        this.disableReplies();
        this.onMedia?.({ ...EMPTY_MEDIA });
        this.nativeReady = false;
        this.nativeId = null;
        this.discreteQueue = [];
        this.coalescedMap.clear();
        this.throttleTimers.forEach((id) => window.clearTimeout(id));
        this.throttleTimers.clear();
        this.onConnection(false);
        if (wasConnected) this.onLog("Périphérique BLE déconnecté.");
    };

    private handleWebNotification = (ev: Event): void => {
        const target = ev.target as BluetoothRemoteGATTCharacteristic;
        if (!target.value) return;
        this.handleRaw(this.decoder.decode(target.value));
    };

    private handleRaw(raw: string): void {
        try {
            const parsed = decodeState(raw);
            this.onState(parsed);
        } catch {
            // Notification tronquée par le MTU BLE : lecture complète en repli
            this.refreshState().catch(() => { });
        }
    }

    // ------------------------------------------------------------------
    // Réponses & acquittements
    // ------------------------------------------------------------------

    private enableReplies(): void {
        this.replySupported = true;
        this.nextCmdId = 1;
        this.lastSentId = 0;
        this.lastAckId = 0;
        this.consoleIds.clear();
        this.replyParts.clear();
        this.updateSync();
    }

    private disableReplies(): void {
        this.replySupported = false;
        this.consoleIds.clear();
        this.replyParts.clear();
        if (this.staleTimer !== null) {
            window.clearTimeout(this.staleTimer);
            this.staleTimer = null;
        }
        this.setSync("unsupported");
    }

    private setSync(next: SyncState): void {
        if (next === this.syncState) return;
        this.syncState = next;
        this.onSync?.(next);
    }

    private updateSync(): void {
        if (!this.replySupported) {
            this.setSync("unsupported");
            return;
        }
        if (this.lastAckId >= this.lastSentId) {
            if (this.staleTimer !== null) {
                window.clearTimeout(this.staleTimer);
                this.staleTimer = null;
            }
            this.setSync("synced");
            return;
        }
        if (this.syncState !== "stale") this.setSync("pending");
        if (this.staleTimer === null) {
            this.staleTimer = window.setTimeout(() => {
                this.staleTimer = null;
                if (this.lastAckId < this.lastSentId) this.setSync("stale");
            }, ACK_STALE_MS);
        }
    }

    private handleWebReplyNotification = (ev: Event): void => {
        const target = ev.target as BluetoothRemoteGATTCharacteristic;
        if (!target.value) return;
        const v = target.value;
        this.handleReplyBytes(new Uint8Array(v.buffer.slice(v.byteOffset, v.byteOffset + v.byteLength)));
    };

    private handleReplyBytes(bytes: Uint8Array): void {
        const nl = bytes.indexOf(10);
        if (nl < 0) return;
        const header = new TextDecoder().decode(bytes.subarray(0, nl)).split(",").map((x) => Number(x));
        if (header.length < 5 || header.some((x) => !Number.isFinite(x))) return;
        const [ack, id, ok, part, count] = header;
        const chunk = bytes.slice(nl + 1);

        if (ack > this.lastAckId) this.lastAckId = ack;
        this.updateSync();

        // Réassemblage multi-notifications (texte découpé sur frontières UTF-8)
        let entry = this.replyParts.get(id);
        if (!entry || entry.count !== count) {
            entry = { count, parts: new Array(count).fill(undefined) };
            this.replyParts.set(id, entry);
        }
        if (part >= 1 && part <= count) entry.parts[part - 1] = chunk;
        if (entry.parts.some((p) => p === undefined)) return;
        this.replyParts.delete(id);

        const total = entry.parts.reduce((n, p) => n + (p?.length ?? 0), 0);
        const merged = new Uint8Array(total);
        let off = 0;
        for (const p of entry.parts) {
            if (!p) continue;
            merged.set(p, off);
            off += p.length;
        }
        const fromConsole = this.consoleIds.delete(id);
        this.onReply?.({ id, ok: ok === 1, text: this.decoder.decode(merged), fromConsole });
    }

    private handleWebMediaNotification = (ev: Event): void => {
        const target = ev.target as BluetoothRemoteGATTCharacteristic;
        if (!target.value) return;
        this.handleMediaRaw(this.decoder.decode(target.value));
    };

    private handleMediaRaw(raw: string): void {
        try {
            this.onMedia?.(decodeMediaWire(JSON.parse(raw) as Partial<MediaWire>));
        } catch {
            // Notification tronquée : relecture complète (lecture longue BLE)
            this.refreshMedia().catch(() => { });
        }
    }

    async refreshMedia(): Promise<void> {
        try {
            let raw: string;
            if (this.isNative) {
                if (!this.nativeId) return;
                raw = this.decoder.decode(await BleClient.read(this.nativeId, BLE_UUIDS.SERVICE, BLE_UUIDS.MEDIA));
            } else {
                if (!this.mediaChar) return;
                raw = this.decoder.decode(await this.mediaChar.readValue());
            }
            this.onMedia?.(decodeMediaWire(JSON.parse(raw) as Partial<MediaWire>));
        } catch {
            /* firmware sans MEDIA ou lecture concurrente : ignoré */
        }
    }

    private handleLightRaw(kind: LightKind, raw: string): void {
        try {
            this.onLight?.(kind, JSON.parse(raw));
        } catch {
            // Notification tronquée : relecture complète
            this.refreshLights(kind).catch(() => { });
        }
    }

    /** Relit LED et/ou DMX ; signale `null` si la caractéristique n'existe pas. */
    async refreshLights(only?: LightKind): Promise<void> {
        for (const kind of (only ? [only] : ["led", "dmx"]) as LightKind[]) {
            const uuid = LIGHT_UUIDS[kind === "led" ? "LED" : "DMX"];
            try {
                let raw: string;
                if (this.isNative) {
                    if (!this.nativeId) return;
                    raw = this.decoder.decode(await BleClient.read(this.nativeId, BLE_UUIDS.SERVICE, uuid));
                } else {
                    const ch = this.lightChars[kind];
                    if (!ch) {
                        this.onLight?.(kind, null);
                        continue;
                    }
                    raw = this.decoder.decode(await ch.readValue());
                }
                this.onLight?.(kind, JSON.parse(raw));
            } catch {
                this.onLight?.(kind, null);
            }
        }
    }

    private handleOtaRaw(raw: string): void {
        try {
            this.onOta?.(JSON.parse(raw));
        } catch {
            this.refreshOta().catch(() => { });
        }
    }

    /** Relit CHAR_OTA ; signale `null` si la caractéristique n'existe pas. */
    async refreshOta(): Promise<void> {
        try {
            let raw: string;
            if (this.isNative) {
                if (!this.nativeId) return;
                raw = this.decoder.decode(await BleClient.read(this.nativeId, BLE_UUIDS.SERVICE, OTA_UUID));
            } else {
                if (!this.otaChar) {
                    this.onOta?.(null);
                    return;
                }
                raw = this.decoder.decode(await this.otaChar.readValue());
            }
            this.onOta?.(JSON.parse(raw));
        } catch {
            this.onOta?.(null);
        }
    }

    private handleBatteryRaw(raw: string): void {
        try {
            this.onBattery?.(JSON.parse(raw));
        } catch {
            this.refreshBattery().catch(() => { });
        }
    }

    /** Relit CHAR_BAT ; signale `null` si la caractéristique n'existe pas. */
    async refreshBattery(): Promise<void> {
        try {
            let raw: string;
            if (this.isNative) {
                if (!this.nativeId) return;
                raw = this.decoder.decode(await BleClient.read(this.nativeId, BLE_UUIDS.SERVICE, BATTERY_UUID));
            } else {
                if (!this.batteryChar) {
                    this.onBattery?.(null);
                    return;
                }
                raw = this.decoder.decode(await this.batteryChar.readValue());
            }
            this.onBattery?.(JSON.parse(raw));
        } catch {
            this.onBattery?.(null);
        }
    }

    /** Taille utile max d'un paquet OTA (MTU − 3 − 4 o d'en-tête), bornée à 496 o. */
    async otaChunkSize(): Promise<number> {
        if (this.isNative && this.nativeId) {
            try {
                const mtu = await BleClient.getMtu(this.nativeId);
                return Math.max(16, Math.min(496, mtu - 7));
            } catch {
                return 176;
            }
        }
        // Web Bluetooth ne donne pas le MTU : valeur prudente
        return 176;
    }

    /** Paquet de données OTA (offset uint32 LE + données), écriture sans réponse. */
    async writeOtaPacket(packet: Uint8Array): Promise<void> {
        if (this.isNative) {
            if (!this.nativeId) throw new Error("Enceinte déconnectée");
            await BleClient.writeWithoutResponse(
                this.nativeId,
                BLE_UUIDS.SERVICE,
                OTA_UUID,
                new DataView(packet.buffer, packet.byteOffset, packet.byteLength)
            );
        } else {
            if (!this.otaChar) throw new Error("Enceinte déconnectée");
            await this.otaChar.writeValueWithoutResponse(packet as BufferSource);
        }
    }

    async refreshState(): Promise<void> {
        let raw: string;
        if (this.isNative) {
            if (!this.nativeId) return;
            const dv = await BleClient.read(this.nativeId, BLE_UUIDS.SERVICE, BLE_UUIDS.STATE);
            raw = this.decoder.decode(dv);
        } else {
            if (!this.stateChar) return;
            raw = this.decoder.decode(await this.stateChar.readValue());
        }
        const parsed = decodeState(raw);
        this.onState(parsed);
    }

    private meterChar: BluetoothRemoteGATTCharacteristic | null = null;
    private meterHandler: ((ev: Event) => void) | null = null;

    /**
     * Indicateurs en direct : s'abonne à CHAR_METER (le firmware n'envoie que pendant l'abonnement),
     * `null` désabonne. Renvoie `false` si l'enceinte n'a pas la caractéristique.
     */
    async watchMeter(listener: MeterListener | null): Promise<boolean> {
        const parse = (raw: string) => {
            try {
                listener?.(JSON.parse(raw));
            } catch {
                /* trame tronquée : la suivante arrive dans 100 ms */
            }
        };
        try {
            if (this.isNative) {
                if (!this.nativeId) return false;
                if (!listener) {
                    await BleClient.stopNotifications(this.nativeId, BLE_UUIDS.SERVICE, BLE_UUIDS.METER);
                    return true;
                }
                await BleClient.startNotifications(this.nativeId, BLE_UUIDS.SERVICE, BLE_UUIDS.METER, (dv) =>
                    parse(this.decoder.decode(dv))
                );
                return true;
            }
            if (this.meterChar) {
                if (this.meterHandler) this.meterChar.removeEventListener("characteristicvaluechanged", this.meterHandler);
                await this.meterChar.stopNotifications().catch(() => { });
                this.meterChar = null;
                this.meterHandler = null;
            }
            if (!listener) return true;
            if (!this.device?.gatt?.connected) return false;
            const service = await this.device.gatt.getPrimaryService(BLE_UUIDS.SERVICE);
            const ch = await service.getCharacteristic(BLE_UUIDS.METER);
            this.meterHandler = (ev: Event) => {
                const v = (ev.target as BluetoothRemoteGATTCharacteristic).value;
                if (v) parse(this.decoder.decode(v));
            };
            ch.addEventListener("characteristicvaluechanged", this.meterHandler);
            await ch.startNotifications();
            this.meterChar = ch;
            return true;
        } catch {
            return false;
        }
    }

    private async readCharText(charUuid: string): Promise<string | null> {
        if (this.isNative) {
            if (!this.nativeId) return null;
            const dv = await BleClient.read(this.nativeId, BLE_UUIDS.SERVICE, charUuid);
            return this.decoder.decode(dv);
        }
        if (!this.device?.gatt?.connected) return null;
        const service = await this.device.gatt.getPrimaryService(BLE_UUIDS.SERVICE);
        const ch = await service.getCharacteristic(charUuid);
        const dv = await ch.readValue();
        return this.decoder.decode(dv);
    }

    async readPeqState(): Promise<{
        calEnabled: boolean;
        eqMode: EqMode;
        calBands: PeqBand[];
        userBands: PeqBand[];
    } | null> {
        try {
            const calRaw = await this.readCharText(BLE_UUIDS.CAL);
            const peqRaw = await this.readCharText(BLE_UUIDS.PEQ);
            if (!calRaw || !peqRaw) return null;

            const calJson = JSON.parse(calRaw) as { en?: number; eqm?: number; b?: number[][] };
            const peqJson = JSON.parse(peqRaw) as { b?: number[][] };
            const decodeBank = (rows?: number[][]): PeqBand[] =>
                DEFAULT_PEQ15_BANDS.map((def, idx) => {
                    const r = rows?.[idx];
                    if (!r || r.length < 5) return { ...def };
                    const type: PeqFilterType = r[3] === 1 ? "ls" : r[3] === 2 ? "hs" : "pk";
                    return {
                        id: idx + 1,
                        freq: Number(r[0]) || def.freq,
                        gain: Number(r[1]) || 0,
                        q: Number(r[2]) || 1.4,
                        type,
                        enabled: r[4] !== 0,
                    };
                });

            return {
                calEnabled: calJson.en === 1,
                eqMode: calJson.eqm === 1 ? "peq15" : "simple",
                calBands: decodeBank(calJson.b),
                userBands: decodeBank(peqJson.b),
            };
        } catch {
            return null;
        }
    }

    sendCommand(cmd: string): void {
        if (!this.canWrite) return;
        this.discreteQueue.push({ cmd, fromConsole: false });
        void this.flushQueue();
    }

    /** Commande saisie dans la console : sa réponse texte sera remontée (onReply.fromConsole). */
    sendConsoleCommand(cmd: string): void {
        if (!this.canWrite) return;
        this.discreteQueue.push({ cmd, fromConsole: true });
        void this.flushQueue();
    }

    sendThrottled(coalesceKey: string, cmd: string, delayMs = 45): void {
        if (!this.canWrite) return;
        const prev = this.throttleTimers.get(coalesceKey);
        if (prev !== undefined) window.clearTimeout(prev);

        const timer = window.setTimeout(() => {
            this.throttleTimers.delete(coalesceKey);
            this.coalescedMap.set(coalesceKey, cmd);
            void this.flushQueue();
        }, delayMs);

        this.throttleTimers.set(coalesceKey, timer);
    }

    private async writeRaw(cmd: string, fromConsole = false): Promise<void> {
        let wire = cmd;
        if (this.replySupported) {
            const id = this.nextCmdId++;
            wire = `#${id} ${cmd}`;
            this.lastSentId = id;
            if (fromConsole) this.consoleIds.add(id);
            this.updateSync();
        }
        const bytes = this.encoder.encode(wire);
        if (this.isNative) {
            if (!this.nativeId) return;
            await BleClient.writeWithoutResponse(
                this.nativeId,
                BLE_UUIDS.SERVICE,
                BLE_UUIDS.CMD,
                new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)
            );
        } else if (this.cmdChar) {
            await this.cmdChar.writeValueWithoutResponse(bytes);
        }
    }

    private async flushQueue(): Promise<void> {
        if (this.flushing || !this.canWrite) return;
        this.flushing = true;

        try {
            while (this.canWrite && (this.discreteQueue.length > 0 || this.coalescedMap.size > 0)) {
                let nextCmd: string | undefined;
                let fromConsole = false;
                if (this.discreteQueue.length > 0) {
                    const item = this.discreteQueue.shift();
                    nextCmd = item?.cmd;
                    fromConsole = item?.fromConsole ?? false;
                } else {
                    const firstKey = this.coalescedMap.keys().next().value;
                    if (firstKey !== undefined) {
                        nextCmd = this.coalescedMap.get(firstKey);
                        this.coalescedMap.delete(firstKey);
                    }
                }
                if (!nextCmd) continue;
                // Attend les acquittements plutôt que de saturer la file (1 s max si les acks se perdent)
                const deadline = Date.now() + 1000;
                while (this.replySupported && this.lastSentId - this.lastAckId >= CMD_WINDOW && Date.now() < deadline) {
                    await new Promise((r) => window.setTimeout(r, 10));
                }
                await this.writeRaw(nextCmd, fromConsole);
                this.onLog(`> ${nextCmd}`);
            }
        } catch (err) {
            const msg = err instanceof Error ? err.message : String(err);
            this.onLog(`Erreur BLE : ${msg}`);
        } finally {
            this.flushing = false;
        }
    }
}
