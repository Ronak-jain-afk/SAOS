#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT_DIR}"

make -C buildroot O="$(pwd)/output" BR2_EXTERNAL="$(pwd)/external" myos_defconfig
make -C output -j"$(nproc)"
