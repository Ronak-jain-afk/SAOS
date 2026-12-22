#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ISO="${ROOT_DIR}/output/images/rootfs.iso9660"

if [[ ! -f "${ISO}" ]]; then
    echo "Error: Missing ${ISO}. Run scripts/build.sh first." >&2
    exit 1
fi

if command -v qemu-system-x86_64 >/dev/null 2>&1; then
    QEMU_BIN="qemu-system-x86_64"
elif [[ -x "${ROOT_DIR}/output/host/bin/qemu-system-x86_64" ]]; then
    QEMU_BIN="${ROOT_DIR}/output/host/bin/qemu-system-x86_64"
else
    echo "Error: qemu-system-x86_64 not found on PATH or in output/host/bin." >&2
    exit 1
fi

DISPLAY_ARGS=(-vga std -usb -device usb-tablet -serial stdio)
for arg in "$@"; do
    if [[ "${arg}" == "-nographic" ]]; then
        DISPLAY_ARGS=()
        break
    fi
done

exec "${QEMU_BIN}" \
    -cdrom "${ISO}" \
    -boot d \
    -m 2048 \
    -enable-kvm \
    "${DISPLAY_ARGS[@]}" \
    -netdev user,id=net0 \
    -device virtio-net-pci,netdev=net0 \
    -device intel-hda \
    -device hda-duplex \
    "$@"
