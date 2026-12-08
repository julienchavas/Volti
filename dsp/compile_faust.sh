#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DSP_FILE="${ROOT_DIR}/dsp/dynamic_bass.dsp"
OUT_FILE="${ROOT_DIR}/main/dsp/dynamic_bass_dsp.h"

if ! command -v faust >/dev/null 2>&1; then
    echo "ERROR: 'faust' compiler not found in PATH." >&2
    echo "Install Faust locally (e.g. 'sudo apt install faust' or from faust.grame.fr)" >&2
    echo "or export via https://faustide.grame.fr/ (Platform: source, Architecture: cplusplus)." >&2
    exit 1
fi

echo "[compile_faust] Compiling ${DSP_FILE} -> ${OUT_FILE}..."
faust -lang cpp -scal -cn DynamicBassDSP "${DSP_FILE}" -o "${OUT_FILE}"
echo "[compile_faust] Done."
