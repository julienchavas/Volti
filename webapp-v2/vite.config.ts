import { defineConfig } from "vite";
import preact from "@preact/preset-vite";
import { VitePWA } from "vite-plugin-pwa";

export default defineConfig({
    base: "./",
    plugins: [
        preact(),
        VitePWA({
            registerType: "autoUpdate",
            workbox: { skipWaiting: true, clientsClaim: true, cleanupOutdatedCaches: true },
            manifest: {
                name: "Volti",
                short_name: "Volti",
                description: "Application de l'enceinte Volti",
                theme_color: "#08090c",
                background_color: "#08090c",
                display: "standalone",
                orientation: "portrait",
                icons: [
                    { src: "icon-192.png", sizes: "192x192", type: "image/png", purpose: "any maskable" },
                    { src: "icon-512.png", sizes: "512x512", type: "image/png", purpose: "any maskable" },
                ],
            },
        }),
    ],
});
