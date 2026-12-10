import { useEffect, useState } from "preact/hooks";
import { MediaCommand, MediaPlayStatus, MediaTrackInfo } from "../types/volti";
import { Icon } from "../ui/icons";

interface Props {
    media: MediaTrackInfo;
    disabled?: boolean;
    onCommand: (cmd: MediaCommand) => void;
}

const fmtTime = (ms: number) => {
    const s = Math.max(0, Math.floor(ms / 1000));
    return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, "0")}`;
};

/** Pochette générée : pas d'image via AVRCP, on compose une vignette à partir du titre. */
function Cover({ seed, playing }: { seed: string; playing: boolean }) {
    let h = 0;
    for (let i = 0; i < seed.length; i++) h = (h * 31 + seed.charCodeAt(i)) >>> 0;
    const bars = Array.from({ length: 9 }, (_, i) => 22 + ((h >> (i * 3)) & 7) * 8);
    const initial = (seed.trim()[0] ?? "♪").toUpperCase();
    return (
        <div class={`cover ${playing ? "playing" : ""}`} aria-hidden="true">
            <span class="cover-initial">{initial}</span>
            <span class="cover-bars">
                {bars.map((b, i) => (
                    <i key={i} style={{ height: `${b}%`, animationDelay: `${i * 90}ms` }} />
                ))}
            </span>
        </div>
    );
}

export function NowPlaying({ media, disabled, onCommand }: Props) {
    const playing = media.status === MediaPlayStatus.Playing;
    const [, tick] = useState(0);

    useEffect(() => {
        if (!playing) return;
        const id = window.setInterval(() => tick((n) => n + 1), 500);
        return () => window.clearInterval(id);
    }, [playing]);

    const pos = Math.min(
        media.durationMs || Infinity,
        media.positionMs + (playing ? Date.now() - media.receivedAt : 0)
    );
    const pct = media.durationMs > 0 ? (pos / media.durationMs) * 100 : 0;
    const hasTrack = media.connected && (media.title || media.artist);
    const off = disabled || !media.connected;

    return (
        <div class={`now-playing ${off ? "is-off" : ""}`}>
            <div class="np-main">
                <Cover seed={media.artist || media.title || "Volti"} playing={playing} />
                <div class="np-text">
                    <span class="np-title">
                        {hasTrack ? media.title || "Titre inconnu" : media.connected ? "Prêt à jouer" : "Aucune lecture"}
                    </span>
                    <span class="np-artist">
                        {hasTrack
                            ? [media.artist, media.album].filter(Boolean).join(" · ")
                            : media.connected
                              ? "Lancez la musique sur votre téléphone"
                              : "Connectez un téléphone en Bluetooth audio"}
                    </span>
                </div>
            </div>

            <div class="np-progress" aria-hidden={media.durationMs === 0}>
                <div class="np-bar">
                    <span style={{ width: `${pct}%` }} />
                </div>
                <div class="np-times">
                    <span>{media.durationMs > 0 ? fmtTime(pos) : ""}</span>
                    <span>{media.durationMs > 0 ? fmtTime(media.durationMs) : ""}</span>
                </div>
            </div>

            <div class="np-controls">
                <button class="icon-btn lg" disabled={off} onClick={() => onCommand("prev")} aria-label="Précédent">
                    <Icon name="prev" size={24} />
                </button>
                <button
                    class="play-btn"
                    disabled={off}
                    onClick={() => onCommand("toggle")}
                    aria-label={playing ? "Pause" : "Lecture"}
                >
                    {playing ? <Icon name="pause" size={26} /> : <Icon name="play" size={26} filled />}
                </button>
                <button class="icon-btn lg" disabled={off} onClick={() => onCommand("next")} aria-label="Suivant">
                    <Icon name="next" size={24} />
                </button>
            </div>
        </div>
    );
}
