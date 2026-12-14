#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
COMP_DIR="${ROOT_DIR}/components"

mkdir -p "${COMP_DIR}"

fetch_repo() {
    local name="$1"
    local url="$2"
    local target="${COMP_DIR}/${name}"

    if [ -d "${target}/.git" ]; then
        echo "[fetch_components] ${name} already exists, skipping clone."
    else
        echo "[fetch_components] Cloning ${name}..."
        git clone --depth 1 "${url}" "${target}"
    fi
}

fetch_repo "arduino-audio-tools" "https://github.com/pschatzmann/arduino-audio-tools.git"
fetch_repo "ESP32-A2DP" "https://github.com/pschatzmann/ESP32-A2DP.git"
fetch_repo "codec-sbc" "https://github.com/pschatzmann/codec-sbc.git"
fetch_repo "codec-helix" "https://github.com/pschatzmann/codec-helix.git"

echo "[fetch_components] Done."
