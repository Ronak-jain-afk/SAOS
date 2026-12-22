# MYOS 1.0 (Student Edition)

A minimal, custom `x86_64` Linux desktop OS built from scratch with **Buildroot LTS `2026.02.3`** using a clean `BR2_EXTERNAL` tree (`MYOS`). It boots straight into a lightweight Openbox desktop as a non-root `student` user with `sudo`, USB auto-mounting, ALSA audio, a custom GTK 3 Control Center, and selective hardware firmware — packaged as a **162 MiB hybrid BIOS + UEFI Live ISO** that runs entirely from RAM.

---

## Features

- **Minimal Base & Kernel**
  - Linux `6.18.7` (`x86_64`) with custom fragment (`external/board/myos/linux.fragment`) enabling DRM framebuffer emulation (`fbcon`), FAT32/MSDOS/VFAT + NLS (`cp437`, `iso8859-1`, `utf8`), and initramfs (`CONFIG_BLK_DEV_INITRD`, gzip/xz).
  - BusyBox init/coreutils, `eudev` (`3.2.14`) dynamic `/dev` management, and `dhcpcd` (`10.2.4`) automatic Ethernet DHCP.
  - Hostname `myos`, custom `/etc/os-release` (`MYOS 1.0 (Student Edition)`), and custom `/etc/motd`.
- **Lightweight Graphical Desktop**
  - Modular `Xorg` (`modesetting`, `vesa`, `fbdev`, `libinput`, `evdev`) with Mesa3D (`softpipe` + `virgl` + GLX, no LLVM).
  - `Openbox` window manager with custom right-click menu, custom keybindings, and `DejaVu` TrueType fonts.
  - `Tint2` (`17.0.2`) bottom taskbar with clock/date and window list.
  - `feh` wallpaper setter with 4 bundled `1280×800` PNG wallpapers (`default.png`, `forest-mist.png`, `midnight-grid.png`, `sunset-dusk.png`).
  - Auto-login on `tty1` directly into Openbox as `student` (no heavy display manager); `tty2` (`Ctrl+Alt+F2`) stays a standard login shell with `root` fallback.
- **Core Desktop Applications & Utilities**
  - `xterm` terminal emulator
  - `pcmanfm` graphical file manager (with GCC 14 compatibility patches for `libfm` and `pcmanfm`)
  - `mousepad` (`0.5.10`, GTK 3) text editor backed by custom `gtksourceview4` (`4.8.4`) package
  - `dmenu` (`5.4`) application launcher (`Alt+Space`, patched for `@im=none` fallback)
  - `scrot` (`2.0.0`) screenshot tool (`Print` saves to `~/Pictures/`)
  - `xclip` (`0.13`) clipboard CLI
  - `htop` (`3.4.1`) interactive process/resource viewer
  - `xrandr` (`1.5.3`) display resolution utility
- **MYOS Control Center (`myos-welcome`)**
  - Custom native C + GTK 3 application (`external/board/myos/src/myos-welcome.c`) launched automatically on login (with `--autostart` flag and `Show on startup` toggle stored in `~/.config/myos-welcome/no-autostart`).
  - **System Info:** OS name, kernel version, hostname, live uptime, live CPU usage delta, live memory usage, and Quick Launch buttons (`Terminal`, `Files`, `Editor`, `htop`).
  - **Display:** Lists connected outputs/resolutions via `xrandr` and applies mode changes live.
  - **Appearance:** Scans `/usr/share/backgrounds/` with live scaled thumbnail preview and applies wallpapers via `feh`.
  - **Audio & Power:** ALSA `Master` volume slider and mute toggle (`amixer`), plus confirmation-guarded `Reboot` (`sudo reboot`) and `Poweroff` (`sudo poweroff`) buttons.
  - **Wi-Fi:** Lightweight `iw` + `wpa_cli` / `wpa_supplicant` manager with on-demand scanning, deduplicated SSID list, security detection, password prompt, connect/disconnect, and graceful empty-state handling when no adapter is present.
- **Audio & Networking**
  - Plain ALSA (`alsa-lib` + `alsa-utils`: `alsamixer`, `amixer`, `aplay`, `speaker-test`, `alsactl`) — no PulseAudio or PipeWire.
  - Ethernet via `dhcpcd` + `eudev`.
  - Userspace Wi-Fi stack: `iw`, `wireless-regdb`, `wpa_supplicant` (`nl80211` + `wpa_cli`, no NetworkManager).
- **Non-Root Security Model & USB Auto-Mounting**
  - Standard user `student` (`1000:1000`) in groups `wheel,audio,video,input,plugdev` defined in `external/board/myos/users.table`.
  - `sudo` (`1.9.17p2`) with `/etc/sudoers.d/student` (`0440 root:root`) granting `%wheel ALL=(ALL) NOPASSWD: ALL`.
  - Strict ownership and permissions enforced via `external/board/myos/device_table.txt` (including `4755` on `/usr/bin/Xorg` so non-root `student` can launch `startx`).
  - `eudev` automount rule (`99-usb-automount.rules`) + `/usr/local/sbin/usb-automount` mounts removable partitions (`sd[b-z][0-9]*`, plus `sda[0-9]*` when `ID_BUS==usb`) to `/media/<label>` with `student` ownership for FAT32 (`vfat`), and cleanly unmounts and removes the directory on unplug.
- **Bootable Hybrid Live ISO (Real Hardware Ready)**
  - Initramfs linked into `bzImage` (`BR2_TARGET_ROOTFS_INITRAMFS=y`) so the OS runs entirely in RAM (`rootfs` / `tmpfs`).
  - Dual **BIOS (`i386-pc`) + UEFI (`x86_64-efi`)** GRUB `2.12` bootloader with branded 3-second boot menu (`MYOS 1.0 (Student Edition) - Live`).
  - Hybrid MBR + GPT El Torito ISO (`MYOS_LIVE`) repacked by `external/board/myos/post-image.sh` using `xorriso` and GRUB's `boot_hybrid.img`, so the same `.iso9660` boots from CD/DVD, QEMU, or raw USB via `dd`.
  - Selective `linux-firmware` blobs (`20251011`) only — Intel/AMD GPUs (`i915`, `radeon`, `amdgpu`) and Intel/Realtek/Atheros Wi-Fi (`iwlwifi` 7265/8265/9xxx/22000/22260/6E, `rtl81xx`/`87xx`/`88xx`/`rtw88`/`rtw89`, `ath9k_htc` 9271, `ath10k` QCA9377) without bloating the ISO with unused firmware.

---

## Repository Structure

```text
.
├── AGENTS.md                           # Buildroot & project conventions
├── handoff.md                          # Phase-by-phase build & verification log
├── scripts/
│   ├── build.sh                        # Configure myos_defconfig & build images
│   ├── run-qemu.sh                     # Boot bzImage + rootfs.ext2 in QEMU
│   └── run-iso.sh                      # Boot standalone rootfs.iso9660 in QEMU
├── external/                           # BR2_EXTERNAL tree (name: MYOS)
│   ├── Config.in                       # External package menu
│   ├── external.desc                   # BR2_EXTERNAL metadata
│   ├── external.mk                     # External package makefile loader
│   ├── configs/
│   │   └── myos_defconfig              # Minimal saved Buildroot defconfig
│   ├── package/                        # Custom packages absent from BR 2026.02.3
│   │   ├── dmenu/                      # dmenu 5.4
│   │   ├── gtksourceview4/             # gtksourceview 4.8.4 (GTK 3)
│   │   ├── mousepad/                   # mousepad 0.5.10 (GTK 3)
│   │   ├── scrot/                      # scrot 2.0.0
│   │   ├── tint2/                      # tint2 17.0.2
│   │   └── xclip/                      # xclip 0.13
│   ├── patches/                        # BR2_GLOBAL_PATCH_DIR patches
│   │   ├── dmenu/                      # Fallback to @im=none if XOpenIM fails
│   │   ├── libfm/                      # GCC 14 -Wincompatible-pointer-types fixes
│   │   └── pcmanfm/                    # GCC 14 ATK_OBJECT cast fixes
│   └── board/myos/
│       ├── device_table.txt            # Ownership & modes (sudoers.d, Xorg, /media)
│       ├── users.table                 # student user & group definitions
│       ├── linux.fragment              # Kernel fragment (fbcon, FAT32/NLS, initrd)
│       ├── grub.cfg                    # Branded 3s GRUB boot menu
│       ├── grub-efi-builtin.cfg        # Embedded GRUB search/prefix config
│       ├── post-build.sh               # Disables S40xorg auto-start
│       ├── post-image.sh               # Repacks GRUB 2 ISO as BIOS+UEFI hybrid
│       ├── src/                        # myos-welcome (Control Center) C source
│       │   ├── Makefile
│       │   └── myos-welcome.c
│       └── overlay/                    # Custom rootfs overlay
│           ├── etc/                    # hostname, inittab, motd, os-release,
│           │                           # sudoers.d/student, udev rules, wpa_supplicant.conf
│           ├── home/student/           # .profile, .xinitrc, .config/openbox/{menu,rc}.xml
│           ├── sbin/autologin          # BusyBox login -f student wrapper
│           ├── usr/bin/myos-welcome    # Stripped x86_64 Control Center binary
│           ├── usr/local/sbin/         # usb-automount helper script
│           └── usr/share/backgrounds/  # 4 bundled 1280x800 wallpapers
├── buildroot/                          # Upstream Buildroot 2026.02.3 (gitignored)
└── output/                             # Out-of-tree build artifacts (gitignored)
```

---

## Build Outputs

After a full build, `output/images/` contains:

| Artifact | Approx. Size | Description |
| --- | --- | --- |
| `rootfs.iso9660` | `162 MiB` | Standalone hybrid BIOS + UEFI Live ISO (`MYOS_LIVE`) |
| `bzImage` | `160 MiB` | Linux `6.18.7` kernel with embedded initramfs & firmware |
| `rootfs.cpio` | `403 MiB` | Uncompressed cpio archive embedded into `bzImage` |
| `rootfs.ext2` | `512 MiB` | Standalone ext2 root filesystem image (for `run-qemu.sh`) |

---

## Prerequisites

Install standard Buildroot host dependencies and QEMU on your Linux host:

- `make`, `gcc`, `g++`, `git`, `cpio`, `unzip`, `rsync`, `patch`, `perl`, `python3`, `wget`, `tar`, `bash`, `diff`, `cmp`, `file`, `flex`, `bison`, `openssl`, `bc`, `nproc`
- `qemu-system-x86_64` with KVM (`/dev/kvm`)

Example on Arch/CachyOS:

```bash
sudo pacman -S base-devel bc cpio unzip rsync wget python perl qemu-desktop
```

---

## Getting Started

### 1. Clone this repository and Buildroot LTS `2026.02.3`

```bash
git clone <your-repo-url> myos
cd myos
git clone --depth 1 --branch 2026.02.3 https://github.com/buildroot/buildroot.git buildroot
```

> Never modify tracked files inside `buildroot/`. All customizations live in `external/`.

### 2. Build the OS

```bash
./scripts/build.sh
```

This applies `external/configs/myos_defconfig` with `BR2_EXTERNAL=$(pwd)/external` and builds out-of-tree into `output/` using all CPU cores.

> **Rebuilding the Control Center:** If you edit `external/board/myos/src/myos-welcome.c`, rebuild the target binary first:
> ```bash
> make -C external/board/myos/src clean all
> ./scripts/build.sh
> ```

> **Saving config changes:** After running `make -C output menuconfig` or `linux-menuconfig`, run:
> ```bash
> make -C output savedefconfig
> ```

---

## Running & Testing

### Boot the Live ISO in QEMU (recommended)

```bash
./scripts/run-iso.sh
```

Boots strictly from `output/images/rootfs.iso9660` (`-cdrom`, `-boot d`, `-m 2048`, `-enable-kvm`, no `-kernel` or `-hda`) with `-vga std`, `virtio-net-pci` networking, and `intel-hda` audio.

### Boot Kernel + ext2 Image in QEMU

```bash
./scripts/run-qemu.sh
```

Add `-snapshot` to discard disk writes across runs, or attach a dummy FAT32 disk image to test USB auto-mounting:

```bash
./scripts/run-qemu.sh -snapshot \
  -drive if=none,id=usbstick,format=raw,file=/path/to/usb.img \
  -device usb-storage,drive=usbstick
```

### Flash to a Real USB Drive

```bash
sudo dd if=output/images/rootfs.iso9660 of=/dev/sdX bs=4M status=progress conv=fsync
```

Replace `/dev/sdX` with your target USB block device (double-check with `lsblk` first!). The hybrid ISO boots on both legacy BIOS and UEFI `x86_64` machines.

---

## Default Credentials

| User | Password | Notes |
| --- | --- | --- |
| `student` | `student` | Auto-logged into Openbox on `tty1`; passwordless `sudo` via `%wheel` |
| `root` | *(empty)* | Fallback login on `tty2` (`Ctrl+Alt+F2`) and serial console |

---

## Keyboard Shortcuts & Desktop Menu

- **`Alt+Space`** — Open `dmenu_run` application launcher
- **`Print`** — Take a screenshot with `scrot` (saved to `~/Pictures/screenshot-YYYYMMDD-HHMMSS.png`)
- **`Alt+Tab` / `Alt+Shift+Tab`** — Cycle windows
- **`Alt+F4`** — Close focused window
- **`Win+F1`..`F4`** — Switch between desktops 1–4
- **`Win+d`** — Toggle show desktop
- **`Ctrl+Alt+F2`** — Switch to `tty2` console login (`root` fallback)
- **Right-click desktop** — Open custom MYOS menu (`Terminal`, `Files`, `Editor`, `Control Center`, `Reboot`, `Poweroff`)

---

## Hardware Notes & Caveats

- **Real-hardware Wi-Fi drivers:** Selective Wi-Fi firmware blobs (`iwlwifi`, `rtw88`, `rtw89`, `rtlwifi`, `ath9k_htc`, `ath10k`), `iw`, `wireless-regdb`, and `wpa_supplicant` are already bundled in the ISO. However, the base QEMU kernel config leaves `CONFIG_WIRELESS` and `CONFIG_WLAN` unset — to enable live Wi-Fi on a laptop, add `CONFIG_CFG80211=y`, `CONFIG_MAC80211=y`, and the needed driver options (e.g., `CONFIG_IWLWIFI=m`, `CONFIG_RTW88=m`) to `external/board/myos/linux.fragment` and rebuild.
- **Control Center Wi-Fi privilege escalation:** `myos-welcome.c` currently invokes `iw`, `wpa_supplicant`, and `wpa_cli` directly (without `sudo`), which works as `root` and will need `sudo` wrapping when driving real Wi-Fi hardware as `student`.
- **Hybrid ISO implementation note:** Buildroot `2026.02.3`'s `BR2_TARGET_ROOTFS_ISO9660_HYBRID` option only supports `ISOLINUX`. This project keeps GRUB 2 (`i386-pc` + `x86_64-efi`) and runs `external/board/myos/post-image.sh` with `xorriso` + GRUB's `boot_hybrid.img` to produce a genuine BIOS + UEFI hybrid ISO.
- **Minor non-blocking warnings:** `Xorg.0.log` logs unresolved symbol warnings for unused fallback drivers `fbdev` and `vesa` (display runs cleanly on `modesetting`). `pcmanfm` and `mousepad` log minor icon/schema warnings because no target SVG icon theme (`librsvg`) is enabled.

---

## License

This project's custom configuration, scripts, overlay, and `myos-welcome` source code are licensed under the **Apache License 2.0** — see [LICENSE](LICENSE) for full details.

Third-party software, the Linux kernel, Buildroot packages, and firmware blobs built into the image remain subject to their respective upstream licenses.
