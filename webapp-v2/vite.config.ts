import { defineConfig } from "vite";
import preact from "@preact/preset-vite";
import { VitePWA } from "vite-plugin-pwa";
import { readFileSync } from "node:fs";

const pkg = JSON.parse(readFileSync(new URL("./package.json", import.meta.url), "utf-8")) as { version: string };

export default defineConfig({
    base: "./",
    define: { __APP_VERSION__: JSON.stringify(pkg.version) },
    plugins: [
        preact(),
        VitePWA({
            registerType: "autoUpdate",
            workbox: {
                skipWaiting: true,
                clientsClaim: true,
                cleanupOutdatedCaches: true,
                globPatterns: ["**/*.{js,css,html,woff2}"],
            },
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
