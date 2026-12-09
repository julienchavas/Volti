import { useEffect, useState } from "preact/hooks";
import { MediaCommand, MediaPlayStatus, MediaTrackInfo } from "../types/volti";

interface Props {
    media: MediaTrackInfo;
    disabled?: boolean;
    onCommand: (cmd: MediaCommand) => void;
}

function formatTime(ms: number): string {
    if (!Number.isFinite(ms) || ms <= 0) return "0:00";
    const total = Math.floor(ms / 1000);
    const m = Math.floor(total / 60);
    const s = total % 60;
    return `${m}:${s.toString().padStart(2, "0")}`;
}

/** Lecteur AVRCP : titre/artiste, progression interpolée localement, transport. */
export function MediaPlayer({ media, disabled, onCommand }: Props) {
    const playing = media.status === MediaPlayStatus.Playing;
    const [now, setNow] = useState(Date.now());

    // Le firmware ne notifie la position que toutes les ~5 s : on interpole entre deux envois.
    useEffect(() => {
        if (!playing) return;
        const id = window.setInterval(() => setNow(Date.now()), 500);
        return () => window.clearInterval(id);
    }, [playing]);

    const elapsed = playing && media.receivedAt > 0 ? Math.max(0, now - media.receivedAt) : 0;
    const position =
        media.durationMs > 0
            ? Math.min(media.durationMs, media.positionMs + elapsed)
            : media.positionMs + elapsed;
    const pct = media.durationMs > 0 ? (position / media.durationMs) * 100 : 0;

    const hasTrack = media.title.length > 0 || media.artist.length > 0;
    const controlsOff = disabled || !media.connected;

    return (
        <div class={`media-player ${media.connected ? "" : "offline"}`}>
            <div class="media-meta">
                <span class="media-title" title={media.title}>
                    {media.connected ? (hasTrack ? media.title || "Titre inconnu" : "Aucun titre") : "Télécommande indisponible"}
                </span>
                <span class="media-artist" title={media.album}>
                    {media.connected
                        ? [media.artist, media.album].filter((x) => x.length > 0).join(" · ") || "—"
                        : "Connectez un téléphone en Bluetooth audio"}
                </span>
            </div>

            {media.durationMs > 0 && (
                <div class="media-progress">
                    <span>{formatTime(position)}</span>
                    <div class="media-bar">
                        <div class="media-bar-fill" style={{ width: `${pct}%` }} />
                    </div>
                    <span>{formatTime(media.durationMs)}</span>
                </div>
            )}

            <div class="media-controls">
                <button
                    class="media-btn"
                    disabled={controlsOff}
                    onClick={() => onCommand("prev")}
                    aria-label="Piste précédente"
                >
                    ⏮
                </button>
                <button
                    class="media-btn main"
                    disabled={controlsOff}
                    onClick={() => onCommand(playing ? "pause" : "play")}
                    aria-label={playing ? "Pause" : "Lecture"}
                >
                    {playing ? "⏸" : "▶"}
                </button>
                <button
                    class="media-btn"
                    disabled={controlsOff}
                    onClick={() => onCommand("next")}
                    aria-label="Piste suivante"
                >
                    ⏭
                </button>
            </div>
        </div>
    );
}
