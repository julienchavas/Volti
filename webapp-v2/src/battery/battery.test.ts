// Auto-contrôle de la batterie (hors navigateur) :
// npx esbuild src/battery/battery.test.ts --bundle --platform=node --log-level=warning | node
import { BATTERY_CHEMS, calInRange, decodeBattery, packMismatch, parseDecimal, snapCells, validRange, withPack } from "./battery";

let failed = 0;
const check = (ok: boolean, msg: string) => {
    console.log(`${ok ? "PASS" : "FAIL"} ${msg}`);
    if (!ok) failed++;
};

// Trame au format de ParameterManager::batToJson()
const wire =
    '{"mv":48900,"pmv":2187,"pct":70,"rpct":72,"vin":1,"low":0,"ch":1,"s":13,"st":5,"rt":470,"cal":1000,"li":1,"ls":0,"co":0,"vmin":39000,"vmax":54600,"hw":1}';
const b = decodeBattery(JSON.parse(wire));
check(b.pct === 70 && b.rawPct === 72 && b.chem === "liion" && b.vin && b.hw && b.led && !b.cutoff, "décodage CHAR_BAT");

const usb = decodeBattery({ pct: -1, rpct: -1, vin: 0, hw: 1, ch: 1 });
check(usb.pct === null && usb.rawPct === null && !usb.vin, "charge -1 = inconnue (USB)");
check(BATTERY_CHEMS.map((c) => c.id).join() === "off,liion,lifepo4,pb,custom", "ordre des chimies = firmware");

check(snapCells("pb", 13) === 12 && snapCells("liion", 18) === 13 && snapCells("lifepo4", 1) === 2, "cellules ramenées aux valeurs acceptées");
const pb = withPack(b, "pb", 6);
check(pb.vmin === 10500 && pb.vmax === 12720, "plage plomb 12 V");
check(withPack(withPack(b, "off", 13), "custom", 13).vmax === 12600, "personnalisée : bornes d'usine");

check(parseDecimal("48,9") === 48.9 && parseDecimal(" 12.6 ") === 12.6 && parseDecimal("12V") === null && parseDecimal("") === null, "saisie décimale");
check(calInRange(b, 49.5) && !calInRange(b, 30) && !calInRange({ ...b, mv: 0 }, 48), "étalonnage limité à ±20 %");
check(calInRange({ ...b, cal: 1200 }, 48.9 / 1.2), "étalonnage calculé sur la mesure brute");
check(validRange(9, 12.6) && !validRange(12, 12.2) && !validRange(4, 12) && !validRange(40, 61), "bornes personnalisées");
check(packMismatch(b) === null && packMismatch(pb) === "above" && packMismatch({ ...b, mv: 30000 }) === "below", "tension hors plage");
check(packMismatch(usb) === null, "pas d'alerte sur USB");

if (failed) throw new Error(`${failed} échec(s)`);
