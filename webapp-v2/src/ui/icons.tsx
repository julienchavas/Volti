// Jeu d'icônes trait 1,75 px, dessiné pour Volti (aucune dépendance).

const PATHS: Record<string, string> = {
    listen: "M4 13v-1a8 8 0 0 1 16 0v1M4 13h2.5a1.5 1.5 0 0 1 1.5 1.5v3A1.5 1.5 0 0 1 6.5 19H5a1 1 0 0 1-1-1v-5Zm16 0h-2.5a1.5 1.5 0 0 0-1.5 1.5v3a1.5 1.5 0 0 0 1.5 1.5H19a1 1 0 0 0 1-1v-5Z",
    sound: "M6 4v16M12 4v16M18 4v16M3.5 15h5M9.5 8h5M15.5 13h5",
    mic: "M12 3a3 3 0 0 0-3 3v5a3 3 0 0 0 6 0V6a3 3 0 0 0-3-3Zm-6 8a6 6 0 0 0 12 0M12 17v4M9 21h6",
    settings: "M12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6Zm7.4-3a7.4 7.4 0 0 0-.1-1.3l2-1.6-2-3.4-2.4 1a7.6 7.6 0 0 0-2.2-1.3L14.4 3h-4l-.4 2.4a7.6 7.6 0 0 0-2.2 1.3l-2.4-1-2 3.4 2 1.6a7.4 7.4 0 0 0 0 2.6l-2 1.6 2 3.4 2.4-1a7.6 7.6 0 0 0 2.2 1.3l.4 2.4h4l.4-2.4a7.6 7.6 0 0 0 2.2-1.3l2.4 1 2-3.4-2-1.6c.1-.4.1-.9.1-1.3Z",
    play: "M8 5.5v13a.5.5 0 0 0 .8.4l10-6.5a.5.5 0 0 0 0-.8l-10-6.5a.5.5 0 0 0-.8.4Z",
    pause: "M8 5v14M16 5v14",
    prev: "M6 5v14M19 5.5v13a.5.5 0 0 1-.8.4L9 12.4a.5.5 0 0 1 0-.8l9.2-6.5a.5.5 0 0 1 .8.4Z",
    next: "M18 5v14M5 5.5v13a.5.5 0 0 0 .8.4l9.2-6.5a.5.5 0 0 0 0-.8L5.8 5.1a.5.5 0 0 0-.8.4Z",
    plus: "M12 5v14M5 12h14",
    minus: "M5 12h14",
    chevronRight: "M9 6l6 6-6 6",
    chevronLeft: "M15 6l-6 6 6 6",
    chevronDown: "M6 9l6 6 6-6",
    bluetooth: "M7 7l10 10-5 4V3l5 4L7 17",
    reset: "M4 12a8 8 0 1 0 2.3-5.6M4 4v4h4",
    light: "M9 18h6M10 21h4M12 3a6 6 0 0 0-3.6 10.8c.6.5 1 1.2 1 2V16h5.2v-.2c0-.8.4-1.5 1-2A6 6 0 0 0 12 3Z",
    lock: "M6 11h12v10H6zM8.5 11V7.5a3.5 3.5 0 0 1 7 0V11",
    upload: "M12 16V4M7 9l5-5 5 5M5 20h14",
    speaker: "M7 3h10a1 1 0 0 1 1 1v16a1 1 0 0 1-1 1H7a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1Zm5 15a3.5 3.5 0 1 0 0-7 3.5 3.5 0 0 0 0 7Zm0-10.5h.01",
    speakers: "M3 6h8v14H3zM13 4h8v16h-8zM7 16.5a2 2 0 1 0 0-4 2 2 0 0 0 0 4Zm10 0a2 2 0 1 0 0-4 2 2 0 0 0 0 4Z",
    power: "M12 3v8M6.3 6.3a8 8 0 1 0 11.4 0",
    battery: "M4 8h13a1 1 0 0 1 1 1v6a1 1 0 0 1-1 1H4a1 1 0 0 1-1-1V9a1 1 0 0 1 1-1ZM21 11v2M6.5 11v2M10 11v2",
    bell: "M6 16V11a6 6 0 0 1 12 0v5l1.5 2h-15L6 16ZM10 21h4",
    share: "M4 12v7a1 1 0 0 0 1 1h14a1 1 0 0 0 1-1v-7M12 15V3M7.5 7.5 12 3l4.5 4.5",
    wand: "M5 19 15 9M14 4v3M18.5 5.5l-2 2M20 10h-3M9 4.5l.6 1.4L11 6.5l-1.4.6L9 8.5l-.6-1.4L7 6.5l1.4-.6L9 4.5Z",
    meter: "M4 20V10M9 20V4M14 20v-7M19 20v-11",
    ruler: "M3 17 17 3l4 4L7 21l-4-4ZM7 13l2 2M10 10l2 2M13 7l2 2",
    terminal: "M4 5h16v14H4zM7.5 9.5 10 12l-2.5 2.5M12 15h4",
    chip: "M8 8h8v8H8zM10 3v3M14 3v3M10 18v3M14 18v3M3 10h3M3 14h3M18 10h3M18 14h3",
    level: "M4 18h16M6 14h3v4H6zM10.5 10h3v8h-3zM15 6h3v12h-3z",
    voice: "M12 4v16M8 8v8M16 8v8M4 11v2M20 11v2",
    shield: "M12 3 4.5 6v5.5c0 4.5 3.2 8.3 7.5 9.5 4.3-1.2 7.5-5 7.5-9.5V6L12 3Z",
    info: "M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18Zm0-4.5v-5M12 8h.01",
    leave: "M14 4h5a1 1 0 0 1 1 1v14a1 1 0 0 1-1 1h-5M10 16l-4-4 4-4M6 12h10",
    check: "M5 12.5 10 17 19 7",
    close: "M6 6l12 12M18 6 6 18",
    trash: "M4 7h16M10 11v6M14 11v6M6 7l1 13h10l1-13M9 7V4h6v3",
    star: "M12 4l2.4 4.9 5.4.8-3.9 3.8.9 5.4L12 16.4l-4.8 2.5.9-5.4-3.9-3.8 5.4-.8L12 4Z",
    spot: "M5 9.5 14 5v10l-9-4.5v-1ZM14 7.5h2.5M14 12.5h2.5M18.5 5.5l2-1M18.5 14.5l2 1M19 10h2.5M7 11.5 8.5 19",
    flash: "M13 3 5 13.5h6L10 21l8-10.5h-6L13 3Z",
    search: "M10.5 17a6.5 6.5 0 1 0 0-13 6.5 6.5 0 0 0 0 13ZM20 20l-4.5-4.5",
    // Logo V simplifié (deux chevrons) pour les petites tailles, où logo.png devient illisible
    logo: "M3 5l9 15 9-15M7.5 5 12 12.5 16.5 5",
    wave: "M2 12c1.5-5 3.5-5 5 0s3.5 5 5 0 3.5-5 5 0 3.5 5 5 0",
    sliders: "M4 7h8M18 7h2M15 9a2 2 0 1 0 0-4 2 2 0 0 0 0 4ZM4 17h2M12 17h8M9 19a2 2 0 1 0 0-4 2 2 0 0 0 0 4Z",
    ear: "M7 10a5 5 0 1 1 10 0c0 2.6-1.8 3.6-2.8 5.2-.7 1.2-.9 2.4-1.9 3.4A3 3 0 0 1 7.5 17M10 10a2 2 0 1 1 4 0c0 1.2-1 1.6-1.6 2.4",
    compare: "M12 4v16M3 12c1-5 2-5 3 0s2 5 3 0M15 12h6",
    clock: "M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18ZM12 7v5l3 2",
    moon: "M20 14.5A8 8 0 1 1 9.5 4a8 8 0 0 0 10.5 10.5Z",
    loudness: "M3 9v6h4l5 4.5v-15L7 9H3ZM15.5 9a4 4 0 0 1 0 6M18.5 6a8.5 8.5 0 0 1 0 12",
    dialogue: "M5 5h14a1 1 0 0 1 1 1v9a1 1 0 0 1-1 1h-8l-4 3v-3H5a1 1 0 0 1-1-1V6a1 1 0 0 1 1-1ZM8 9h8M8 12h5",
    crossover: "M3 5c7 0 9 14 18 14M3 19c9 0 11-14 18-14",
};

export type IconName = keyof typeof PATHS;

interface Props {
    name: IconName;
    size?: number;
    class?: string;
    filled?: boolean;
}

export function Icon({ name, size = 22, class: cls, filled }: Props) {
    return (
        <svg
            viewBox="0 0 24 24"
            width={size}
            height={size}
            class={`icon ${cls ?? ""}`}
            aria-hidden="true"
            fill={filled ? "currentColor" : "none"}
            stroke="currentColor"
            stroke-width={1.75}
            stroke-linecap="round"
            stroke-linejoin="round"
        >
            <path d={PATHS[name]} />
        </svg>
    );
}
