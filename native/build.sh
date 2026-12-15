#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${ROOT_DIR}/native/lib"
mkdir -p "${OUT_DIR}"

CC="${CC:-cc}"
"${CC}" -std=c11 -O2 -Wall -Wextra -Werror -shared -fPIC \
    -I"${ROOT_DIR}/native" \
    "${ROOT_DIR}/native/avocet_terminal_native.c" \
    -o "${OUT_DIR}/libavocet_terminal_native.so"

echo "Built ${OUT_DIR}/libavocet_terminal_native.so"
