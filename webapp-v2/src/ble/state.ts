import { FW_PARAM_ORDER } from "../sound/catalog";
import type { VoltiState } from "../types/volti";

/** Les lectures et notifications utilisent le même format, choisi pour chaque état. */
export function decodeState(raw: string): Partial<VoltiState> {
    const state = JSON.parse(raw);
    if (!state || typeof state !== "object" || Array.isArray(state)) {
        throw new Error("État BLE invalide");
    }
    const values = state.p;
    if (Array.isArray(values)) {
        if (state.v !== 2 || values.length !== FW_PARAM_ORDER.length || !values.every(Number.isFinite)) {
            throw new Error("État DSP compact invalide");
        }
        state.p = Object.fromEntries(FW_PARAM_ORDER.map((key, i) => [key, values[i]]));
        delete state.v;
    }
    return state;
}
