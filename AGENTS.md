# Project: Minimal Custom Linux OS (Student Edition)

## Architecture & Stack
- Build System: Buildroot (using a BR2_EXTERNAL tree)
- Target Architecture: x86_64
- Emulator: QEMU with KVM (`qemu-system-x86_64`)
- Init & Core: BusyBox + eudev + dhcpcd
- GUI Stack: Xorg + Openbox + Tint2
- Core Apps: xterm, pcmanfm, mousepad, feh

## Workspace Layout
- `buildroot/` -> Upstream Buildroot clone. NEVER edit tracked files here.
- `external/` -> BR2_EXTERNAL tree (`name: MYOS`). All custom configs, overlays, and apps go here.
- `output/` -> Out-of-tree Buildroot build directory (`O=../output`).
- `scripts/` -> Helper scripts (`build.sh`, `run-qemu.sh`).

## Strict Agent Rules
1. Only execute the current phase. Do not pre-configure future phases.
2. Never guess Buildroot `BR2_*` config symbols—verify them against `buildroot/package/` or `buildroot/Config.in` before writing to defconfig.
3. Keep all custom rootfs files inside `external/board/myos/overlay/`.
4. Always run `make savedefconfig` after changing configs so `external/configs/myos_defconfig` stays minimal and clean.
