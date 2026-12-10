#!/usr/bin/env python3
"""Génère manifest.json pour une release GitHub Volti (cf. docs/OTA.md).

Exemple :
  python3 tools/make_release_manifest.py --tag v1.3.0 --fw-version 1.3.0 --proto 1 \
      --app-version 2.1.0 --app-code 21 --fw-note "Ajout DMX" \
      dist/volti-fw-esp32-r1.bin dist/volti-fw-esp32-r2.bin dist/volti.apk

Les binaires firmware doivent s'appeler volti-fw-<chip>-r<hw>.bin ; l'APK volti.apk.
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import sys

REPO = "julienchavas/Volti"
FW_RE = re.compile(r"^volti-fw-(esp32|esp32s31)-r(\d+)\.bin$")


def sha256(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(65536), b""):
            h.update(block)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+", help="volti-fw-*.bin et/ou volti.apk")
    ap.add_argument("--tag", required=True, help="tag de la release GitHub (ex. v1.3.0)")
    ap.add_argument("--fw-version", required=True)
    ap.add_argument("--proto", type=int, required=True, help="version du protocole BLE")
    ap.add_argument("--min-app", default="2.0.0")
    ap.add_argument("--fw-note", action="append", default=[])
    ap.add_argument("--app-version", required=True)
    ap.add_argument("--app-code", type=int, required=True, help="versionCode Android")
    ap.add_argument("--min-fw", default="1.0.0")
    ap.add_argument("--app-note", action="append", default=[])
    ap.add_argument("--app-url", help="URL de l'APK si elle n'est pas dans cette release")
    ap.add_argument("-o", "--output", default="manifest.json")
    args = ap.parse_args()

    base = f"https://github.com/{REPO}/releases/download/{args.tag}/"
    today = datetime.date.today().isoformat()
    builds = {}
    apk_url = args.app_url

    for path in args.files:
        name = os.path.basename(path)
        m = FW_RE.match(name)
        if m:
            builds[f"{m.group(1)}-r{m.group(2)}"] = {
                "url": base + name,
                "size": os.path.getsize(path),
                "sha256": sha256(path),
            }
        elif name == "volti.apk":
            apk_url = base + name
        else:
            print(f"Nom non reconnu : {name} (attendu volti-fw-<chip>-r<hw>.bin ou volti.apk)", file=sys.stderr)
            return 1

    if not builds:
        print("Aucun binaire firmware fourni.", file=sys.stderr)
        return 1
    if not apk_url:
        print("Aucune APK : fournir volti.apk ou --app-url.", file=sys.stderr)
        return 1

    manifest = {
        "schema": 1,
        "fw": {
            "version": args.fw_version,
            "proto": args.proto,
            "date": today,
            "minApp": args.min_app,
            "notes": args.fw_note,
            "builds": builds,
        },
        "app": {
            "version": args.app_version,
            "code": args.app_code,
            "date": today,
            "minFw": args.min_fw,
            "notes": args.app_note,
            "url": apk_url,
            "page": f"https://github.com/{REPO}/releases/latest",
        },
    }
    with open(args.output, "w", encoding="utf-8") as f:
        json.dump(manifest, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print(f"{args.output} : firmware {args.fw_version} ({', '.join(builds)}), app {args.app_version} ({args.app_code})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
