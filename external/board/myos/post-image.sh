#!/bin/sh
set -eu

# Post-image script to rebuild output/images/rootfs.iso9660 as a true
# BIOS+UEFI hybrid ISO (bootable from both CD-ROM and raw USB via dd)
# using GRUB 2's boot_hybrid.img and xorriso.
#
# Note: Buildroot's built-in BR2_TARGET_ROOTFS_ISO9660_HYBRID only supports
# ISOLINUX, not GRUB 2.

BINARIES_DIR="$1"
BUILD_DIR="${BASE_DIR:-$(dirname "${BINARIES_DIR}")}/build"
ISO_TMP="${BUILD_DIR}/buildroot-fs/rootfs.iso9660.tmp"
ISO_OUT="${BINARIES_DIR}/rootfs.iso9660"
HYBRID_MBR="$(find "${BUILD_DIR}" -maxdepth 4 -path '*/grub-core/boot_hybrid.img' | head -n 1)"

if [ ! -d "${ISO_TMP}" ] || [ ! -f "${ISO_TMP}/boot/grub/grub-eltorito.img" ]; then
    echo "post-image.sh: ISO staging directory missing, skipping hybrid repack."
    exit 0
fi

if [ -z "${HYBRID_MBR}" ] || [ ! -f "${HYBRID_MBR}" ]; then
    echo "post-image.sh: grub boot_hybrid.img not found, skipping hybrid repack."
    exit 0
fi

XORRISO="${HOST_DIR}/bin/xorriso"
EFI_ARGS=""
if [ -f "${ISO_TMP}/boot/fat.efi" ]; then
    EFI_ARGS="-eltorito-alt-boot -e boot/fat.efi -no-emul-boot -isohybrid-gpt-basdat"
fi

# Note: ${EFI_ARGS} is intentionally word-split.
# shellcheck disable=SC2086
"${XORRISO}" -as mkisofs \
    -V "MYOS_LIVE" \
    -J -R \
    --grub2-mbr "${HYBRID_MBR}" \
    --grub2-boot-info \
    --protective-msdos-label \
    -b boot/grub/grub-eltorito.img \
    -no-emul-boot \
    -boot-load-size 4 \
    -boot-info-table \
    ${EFI_ARGS} \
    -o "${ISO_OUT}" \
    "${ISO_TMP}"
