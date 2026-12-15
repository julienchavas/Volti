import { defineConfig } from "vite";
import preact from "@preact/preset-vite";
import { VitePWA } from "vite-plugin-pwa";
import { readFileSync } from "node:fs";

const pkg = JSON.parse(readFileSync(new URL("./package.json", import.meta.url), "utf-8")) as { version: string };
// Build stamp shown next to the version: tells two APKs of the same version apart
const build = new Date().toLocaleString("fr-FR", { day: "2-digit", month: "2-digit", hour: "2-digit", minute: "2-digit" });

export default defineConfig({
    base: "./",
    define: { __APP_VERSION__: JSON.stringify(pkg.version), __APP_BUILD__: JSON.stringify(build) },
    plugins: [
        preact(),
        VitePWA({
            registerType: "autoUpdate",
            // Registered from main.tsx, on the web only: in the APK a service worker would keep
            // serving the previous interface after an update
            injectRegister: false,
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
