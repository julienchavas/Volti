// Envoi d'une image firmware à l'enceinte par BLE (contrat : docs/OTA.md §4).
import { OTA_ERRORS, OtaWire } from "./updates";

export type OtaPhase = "idle" | "download" | "prepare" | "send" | "verify" | "reboot" | "error";

export interface OtaProgress {
    phase: OtaPhase;
    /** Octets acquittés par l'enceinte. */
    sent: number;
    total: number;
    version?: string;
    error?: string;
    startedAt?: number;
}

export const OTA_IDLE: OtaProgress = { phase: "idle", sent: 0, total: 0 };

export interface OtaLink {
    send(cmd: string): void;
    writePacket(packet: Uint8Array): Promise<void>;
    chunkSize(): Promise<number>;
}

/** Au plus 8 Kio en vol sans acquittement. */
const WINDOW = 8192;
const STALL_MS = 3000;
const MAX_RETRIES = 5;

class OtaAbort extends Error {}

/**
 * Une session de transfert. `feed()` reçoit chaque notification CHAR_OTA ;
 * `run()` pilote begin → paquets → end et rend la main au redémarrage.
 */
export class OtaSession {
    private last: OtaWire = {};
    private waiters: (() => void)[] = [];
    private aborted = false;

    constructor(private link: OtaLink) {}

    feed(w: OtaWire): void {
        this.last = { ...this.last, ...w };
        const ws = this.waiters;
        this.waiters = [];
        ws.forEach((r) => r());
    }

    abort(): void {
        this.aborted = true;
        this.feed({});
    }

    /** Attend une notification (ou le délai) ; vrai si une notification est arrivée. */
    private next(timeoutMs: number): Promise<boolean> {
        return new Promise((resolve) => {
            const t = window.setTimeout(() => {
                this.waiters = this.waiters.filter((w) => w !== done);
                resolve(false);
            }, timeoutMs);
            const done = () => {
                window.clearTimeout(t);
                resolve(true);
            };
            this.waiters.push(done);
        });
    }

    private check(): void {
        if (this.aborted) throw new OtaAbort("Mise à jour annulée");
        if (this.last.st === 4) throw new Error(OTA_ERRORS[this.last.err ?? 0] ?? "L'enceinte a refusé la mise à jour");
    }

    private async waitFor(pred: (w: OtaWire) => boolean, timeoutMs: number, what: string): Promise<void> {
        const end = Date.now() + timeoutMs;
        while (!pred(this.last)) {
            this.check();
            const left = end - Date.now();
            if (left <= 0) throw new Error(what);
            await this.next(left);
        }
        this.check();
    }

    async run(image: Uint8Array, sha256: string, version: string, onProgress: (p: OtaProgress) => void): Promise<void> {
        const total = image.length;
        const base: OtaProgress = { phase: "prepare", sent: 0, total, version, startedAt: Date.now() };
        onProgress(base);
        this.last = {};
        try {
            this.link.send(`ota begin ${total} ${sha256} ${version}`);
            await this.waitFor((w) => w.st === 1 && w.sz === total, 10000, "L'enceinte ne répond pas");

            const chunk = await this.link.chunkSize();
            let acked = this.last.off ?? 0;
            let next = acked;
            let retries = 0;
            let lastProgressAt = Date.now();
            onProgress({ ...base, phase: "send", sent: acked });

            while (acked < total) {
                this.check();
                while (next < total && next - acked < WINDOW) {
                    const len = Math.min(chunk, total - next);
                    const pkt = new Uint8Array(4 + len);
                    new DataView(pkt.buffer).setUint32(0, next, true);
                    pkt.set(image.subarray(next, next + len), 4);
                    await this.link.writePacket(pkt);
                    next += len;
                }
                await this.next(STALL_MS);
                this.check();
                const off = this.last.off ?? acked;
                if (off > acked) {
                    acked = off;
                    retries = 0;
                    lastProgressAt = Date.now();
                    onProgress({ ...base, phase: "send", sent: acked });
                } else if (Date.now() - lastProgressAt >= STALL_MS) {
                    // Pas de progression : on reprend au dernier octet acquitté
                    if (++retries > MAX_RETRIES) throw new Error("Transfert interrompu, rapprochez le téléphone");
                    acked = off;
                    next = off;
                    lastProgressAt = Date.now();
                }
            }

            onProgress({ ...base, phase: "verify", sent: total });
            this.link.send("ota end");
            await this.waitFor((w) => w.st === 3, 30000, "Vérification trop longue");
            onProgress({ ...base, phase: "reboot", sent: total });
        } catch (e) {
            this.link.send("ota abort");
            onProgress({ ...base, phase: "error", sent: this.last.off ?? 0, error: e instanceof Error ? e.message : String(e) });
            throw e;
        }
    }
}
