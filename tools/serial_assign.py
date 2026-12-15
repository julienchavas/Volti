"""Give the Volti board on <port> its serial number and record it in tools/serials.csv.

usage: python tools/serial_assign.py <port> <type 0-F> <model 00-FF>
       python tools/serial_assign.py --selftest

Serial = 8 hex digits TMMNNNNN: T = speaker type, MM = model, NNNNN = unit number,
incremented per (type, model) from the ledger. A board already in the ledger (same MAC)
gets its number back, e.g. after an erase-flash. The firmware stores it once (`serial set`).
Codes are listed in CONTEXT.md. Needs pyserial (ESP-IDF python env).
"""
import csv
import datetime
import os
import re
import sys
import time

LEDGER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "serials.csv")
FIELDS = ["serial", "type", "model", "unit", "mac", "date"]


def pick_serial(rows, typ, model, mac):
    """Serial for this MAC: the one in the ledger, else the next unit for (type, model)."""
    for r in rows:
        if r["mac"] == mac:
            return int(r["serial"], 16), False
    units = [int(r["unit"]) for r in rows if int(r["type"], 16) == typ and int(r["model"], 16) == model]
    unit = max(units, default=0) + 1
    if unit > 0xFFFFF:
        sys.exit("plus de numéro libre pour ce type/modèle")
    return (typ << 28) | (model << 20) | unit, True


def ask(port, text):
    port.reset_input_buffer()
    port.write((text + "\r\n").encode())
    time.sleep(0.6)
    m = re.search(r"serial: (none|[0-9A-F]{8})\S* .*?mac=([0-9A-F:]{17})", port.read(4096).decode(errors="replace"))
    if not m:
        sys.exit(f"pas de réponse à '{text}' (firmware sans la commande serial ?)")
    return (None if m[1] == "none" else int(m[1], 16)), m[2]


def main():
    import serial  # pyserial

    dev, typ, model = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3], 16)
    if not (0 <= typ <= 0xF and 0 <= model <= 0xFF):
        sys.exit("type 0-F, modèle 00-FF")
    rows = list(csv.DictReader(open(LEDGER))) if os.path.exists(LEDGER) else []

    port = serial.Serial()
    port.port, port.baudrate, port.timeout = dev, 115200, 0.2
    port.dtr = port.rts = False  # opening must not reset the board
    port.open()
    current, mac = ask(port, "serial")
    sn, new = pick_serial(rows, typ, model, mac)
    if current is not None and current != sn and not new:
        sys.exit(f"la carte {mac} a {current:08X} mais le registre dit {sn:08X}")
    if current is None:
        written, _ = ask(port, f"serial set {sn:08X}")
        if written != sn:
            sys.exit(f"écriture refusée ({written})")
    else:
        sn = current  # already programmed: just make sure it is in the ledger
        new = all(r["mac"] != mac for r in rows)
    port.close()

    if new:
        first = not os.path.exists(LEDGER)
        with open(LEDGER, "a", newline="") as f:
            w = csv.DictWriter(f, FIELDS)
            if first:
                w.writeheader()
            w.writerow({"serial": f"{sn:08X}", "type": f"{sn >> 28:X}", "model": f"{(sn >> 20) & 0xFF:02X}",
                        "unit": sn & 0xFFFFF, "mac": mac, "date": datetime.date.today().isoformat()})
    print(f"{mac} -> {sn:08X}" + (" (nouveau)" if new else " (déjà enregistré)"))


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        rows = [{"serial": "10100002", "type": "1", "model": "01", "unit": "2", "mac": "AA"},
                {"serial": "10200001", "type": "1", "model": "02", "unit": "1", "mac": "BB"}]
        assert pick_serial(rows, 1, 1, "CC") == (0x10100003, True)
        assert pick_serial(rows, 1, 3, "CC") == (0x10300001, True)
        assert pick_serial(rows, 1, 1, "BB") == (0x10200001, False)  # known MAC keeps its number
        assert pick_serial([], 0xF, 0xFF, "CC") == (0xFFF00001, True)
        print("selftest OK")
    elif len(sys.argv) == 4:
        main()
    else:
        sys.exit(__doc__)
