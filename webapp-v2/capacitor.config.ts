import type { CapacitorConfig } from "@capacitor/cli";

// appId distinct de la v1 (com.volti.dsp) : les deux applis cohabitent sur le téléphone.
const config: CapacitorConfig = {
    appId: "com.volti.app",
    appName: "Volti",
    webDir: "dist",
    android: { backgroundColor: "#08090c" },
};

export default config;
