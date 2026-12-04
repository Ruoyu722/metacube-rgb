#!/bin/bash
# SPDX-License-Identifier: MIT
# Install the mifs_raw module, its udev rule, and the metacube-rgb tools.
set -euo pipefail

[ "${EUID}" -eq 0 ] || { echo "run with sudo: sudo bash $0"; exit 1; }

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
KVER="$(uname -r)"
KO="$SRC/build/mifs_raw.ko"
GROUP=metacube
TARGET_USER="${SUDO_USER:-}"

if [ ! -f "$KO" ]; then
    echo "build/mifs_raw.ko not found; build it first:"
    echo "  make"
    exit 1
fi

getent group "$GROUP" >/dev/null || groupadd --system "$GROUP"
if [ -n "$TARGET_USER" ]; then
    usermod -aG "$GROUP" "$TARGET_USER"
fi

install -D -m 0644 "$KO" "/lib/modules/$KVER/extra/mifs_raw.ko"
depmod -a "$KVER"

echo mifs_raw > /etc/modules-load.d/metacube-mifs.conf
install -D -m 0644 "$SRC/70-metacube-mifs.rules" /etc/udev/rules.d/70-metacube-mifs.rules
udevadm control --reload-rules

if lsmod | awk '{print $1}' | grep -qx mifs_raw; then
    modprobe -r mifs_raw 2>/dev/null || true
fi
modprobe mifs_raw
udevadm trigger --subsystem-match=misc
udevadm settle

if [ ! -c /dev/mifs ]; then
    echo "error: /dev/mifs was not created" >&2
    exit 1
fi

DEV_MODE="$(stat -c %a /dev/mifs)"
DEV_GROUP="$(stat -c %G /dev/mifs)"
if [ "$DEV_MODE" != "660" ] || [ "$DEV_GROUP" != "$GROUP" ]; then
    echo "warning: /dev/mifs is $DEV_MODE root:$DEV_GROUP, expected 660 root:$GROUP" >&2
    echo "         try: udevadm control --reload-rules && udevadm trigger --subsystem-match=misc" >&2
fi

if [ -n "$TARGET_USER" ] && command -v setfacl >/dev/null 2>&1; then
    setfacl -m "u:$TARGET_USER:rw" /dev/mifs 2>/dev/null || true
fi

install -D -m 0755 "$SRC/metacube-rgb" /usr/local/bin/metacube-rgb
install -D -m 0755 "$SRC/metacube-rgb-ui" /usr/local/bin/metacube-rgb-ui

echo "installed:"
echo "  /lib/modules/$KVER/extra/mifs_raw.ko"
echo "  /etc/modules-load.d/metacube-mifs.conf"
echo "  /etc/udev/rules.d/70-metacube-mifs.rules"
echo "  /usr/local/bin/metacube-rgb"
echo "  /usr/local/bin/metacube-rgb-ui"
if [ -n "$TARGET_USER" ]; then
    echo
    echo "added $TARGET_USER to group $GROUP; new logins inherit it."
    echo "if this session still gets 'Permission denied', log out and back in."
fi
echo
echo "try:  metacube-rgb status"
echo "ui:   metacube-rgb-ui   then open http://127.0.0.1:8765"
