#!/usr/bin/env bash
# -----------------------------------------------------------------------------
# ATTENTION : main/dsp/dynamic_bass_dsp.h est écrit À LA MAIN.
# Il contient des étages absents de dsp/dynamic_bass.dsp (mode Mix/Karaoké,
# écho, passe-haut micro, double PEQ 15 bandes). Ce script ne doit donc JAMAIS
# l'écraser : il génère uniquement une référence Faust dans dsp/generated/,
# utile pour comparer/valider le cœur Dynamic Bass + EQ 3 bandes.
# -----------------------------------------------------------------------------
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DSP_FILE="${ROOT_DIR}/dsp/dynamic_bass.dsp"
OUT_DIR="${ROOT_DIR}/dsp/generated"
OUT_FILE="${OUT_DIR}/dynamic_bass_faust_ref.h"
FIRMWARE_HEADER="${ROOT_DIR}/main/dsp/dynamic_bass_dsp.h"

if ! command -v faust >/dev/null 2>&1; then
    echo "ERROR: 'faust' compiler not found in PATH." >&2
    echo "Install Faust locally (e.g. 'sudo apt install faust' or from faust.grame.fr)." >&2
    exit 1
fi

# Garde-fou : refuse toute sortie qui pointerait vers l'en-tête firmware
if [ "$(realpath -m "${OUT_FILE}")" = "$(realpath -m "${FIRMWARE_HEADER}")" ]; then
    echo "ERROR: refusing to overwrite hand-written ${FIRMWARE_HEADER}" >&2
    exit 1
fi

mkdir -p "${OUT_DIR}"
echo "[compile_faust] Compiling ${DSP_FILE} -> ${OUT_FILE} (reference only)..."
faust -lang cpp -scal -cn DynamicBassFaustRef "${DSP_FILE}" -o "${OUT_FILE}"
echo "[compile_faust] Done. Firmware header ${FIRMWARE_HEADER} left untouched."
