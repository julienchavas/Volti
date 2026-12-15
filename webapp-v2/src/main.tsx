import { render } from "preact";
import { Capacitor } from "@capacitor/core";
import { App } from "./App";
import "./styles.css";

if ("serviceWorker" in navigator) {
    if (Capacitor.isNativePlatform()) {
        // The APK bundles its files: a service worker left by an older build would keep serving
        // the previous interface after an update. Remove it with its caches, then reload once.
        navigator.serviceWorker.getRegistrations().then(async (regs) => {
            if (regs.length === 0) return;
            await Promise.all(regs.map((r) => r.unregister()));
            if ("caches" in window) {
                await Promise.all((await caches.keys()).map((k) => caches.delete(k)));
            }
            if (navigator.serviceWorker.controller) location.reload();
        });
    } else {
        import("virtual:pwa-register").then(({ registerSW }) => registerSW({ immediate: true }));
    }
}

render(<App />, document.getElementById("app")!);
