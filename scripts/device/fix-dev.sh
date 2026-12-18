#!/bin/sh
# fix-dev.sh [chroot_dir] — prepare device nodes, FIFOs, and Ethernet config inside chroot
if [ -n "${1:-}" ]; then
  CHROOT="$1"
elif [ -n "${CHROOT_DIR:-}" ]; then
  CHROOT="$CHROOT_DIR"
elif [ "${DUALBOOT_MODEL:-rx3}" = "xz" ] || { [ -d /data/xz-run/lib ] && [ ! -d /data/rbx3-run/lib ]; }; then
  CHROOT="/data/xz-run"
else
  CHROOT="/data/rbx3-run"
fi

mkdir -p "$CHROOT" "$CHROOT/proc" "$CHROOT/sys" "$CHROOT/tmp" "$CHROOT/etc"

umount "$CHROOT/dev" 2>/dev/null
rm -rf "$CHROOT/dev"
mkdir -p "$CHROOT/dev"
mount --bind /dev "$CHROOT/dev"
mountpoint -q "$CHROOT/proc" || mount --bind /proc "$CHROOT/proc"
mountpoint -q "$CHROOT/sys"  || mount --bind /sys  "$CHROOT/sys"
mountpoint -q "$CHROOT/tmp"  || mount --bind /tmp  "$CHROOT/tmp"

# Ensure USB/media mount roots exist inside host & chroot
mkdir -p /media/usb1 /media/usb2 "$CHROOT/media/usb1" "$CHROOT/media/usb2"

echo "chroot: $CHROOT"
echo "fb0: $(ls -la "$CHROOT/dev/fb0" 2>/dev/null | awk '{print $1}')"
echo "dev mounted: $(mountpoint -q "$CHROOT/dev" && echo yes)"

# FIFOs for devices that threads poll/read, preventing 100% CPU busy-spin:
# (RX3 uses subucom_spi1.0/2.0/rdy3.0/rdy4.0; XZ uses subucom_spi3.0/3.1)
for d in subucom_spi1.0 subucom_spi2.0 subucom_spi3.0 subucom_spi3.1 subucom_spi_rdy3.0 subucom_spi_rdy4.0 hidg0; do
  rm -f "$CHROOT/dev/$d"
  mkfifo "$CHROOT/dev/$d" 2>/dev/null || mknod "$CHROOT/dev/$d" p
  chmod 666 "$CHROOT/dev/$d" 2>/dev/null
done

# Regular file stubs for ioctl-only devices and polled GPIOs (TSC2007 + AK4187 touch):
for d in printkdrv0 tsc2007_2-0048 ak4187_2-0048 gpiodrv; do
  rm -f "$CHROOT/dev/$d" 2>/dev/null
  touch "$CHROOT/dev/$d"
  chmod 666 "$CHROOT/dev/$d" 2>/dev/null
done

# Ensure paudiog0 is NOT present so JUCE skips gadget audio ioctl
rm -f "$CHROOT/dev/paudiog0"

# Block /dev/mem to prevent rbp from reading unmapped i.MX6 registers
chmod 000 /dev/mem "$CHROOT/dev/mem" 2>/dev/null

# Ensure udev FIFOs exist in /tmp for USB stick detection:
for f in udev_usb1 udev_usb2 udev_usbctn1 udev_usbctn2; do
  [ -p /tmp/$f ] || { rm -f /tmp/$f; mkfifo /tmp/$f; chmod 666 /tmp/$f; }
done

# Standard mtab symlink for POSIX getmntent / vfs_getfsys
ln -sf /proc/mounts "$CHROOT/etc/mtab" 2>/dev/null

# Ethernet (eth0) DNS / hosts / TLS CA visibility inside chroot (no Wi-Fi):
if [ -d /sys/class/net/eth0 ]; then
  ip link set eth0 up 2>/dev/null || ifconfig eth0 up 2>/dev/null || true
fi
if [ -r /etc/resolv.conf ] && ! mountpoint -q "$CHROOT/etc/resolv.conf" 2>/dev/null; then
  rm -f "$CHROOT/etc/resolv.conf"
  touch "$CHROOT/etc/resolv.conf"
  mount --bind /etc/resolv.conf "$CHROOT/etc/resolv.conf" 2>/dev/null || cp -L /etc/resolv.conf "$CHROOT/etc/resolv.conf" 2>/dev/null || true
fi
if [ -r /etc/hosts ] && ! mountpoint -q "$CHROOT/etc/hosts" 2>/dev/null; then
  rm -f "$CHROOT/etc/hosts"
  touch "$CHROOT/etc/hosts"
  mount --bind /etc/hosts "$CHROOT/etc/hosts" 2>/dev/null || cp -L /etc/hosts "$CHROOT/etc/hosts" 2>/dev/null || true
fi
if [ -d /etc/ssl/certs ] && ! mountpoint -q "$CHROOT/etc/ssl/certs" 2>/dev/null; then
  mkdir -p "$CHROOT/etc/ssl/certs"
  mount --bind /etc/ssl/certs "$CHROOT/etc/ssl/certs" 2>/dev/null || true
fi

echo "stubs done"
