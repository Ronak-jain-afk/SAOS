#!/bin/sh
set -eu

TARGET_DIR="$1"

# Do not start Xorg via init.d; home/student/.profile launches startx on tty1.
rm -f "${TARGET_DIR}/etc/init.d/S40xorg"
