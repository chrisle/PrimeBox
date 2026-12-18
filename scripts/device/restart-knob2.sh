#!/bin/sh
# restart rbp with knobshim2 (Prime 4 JC11 & Prime GO JP11 surface mapping + storage auto-detection)
# Clean native speed launcher (no strace, direct chroot execution)

for arg in "$@"; do
    case "$arg" in
        --model=*) DUALBOOT_MODEL="${arg#*=}" ;;
        xz|rx3|auto) DUALBOOT_MODEL="$arg" ;;
    esac
done

DUALBOOT_MODEL="${DUALBOOT_MODEL:-auto}"
if [ "$DUALBOOT_MODEL" = "auto" ]; then
    if [ -x /data/xz-run/lib/ld-linux.so.3 ]; then
        DUALBOOT_MODEL="xz"
    else
        DUALBOOT_MODEL="rx3"
    fi
fi
export DUALBOOT_MODEL

if [ "$DUALBOOT_MODEL" = "xz" ]; then
    CHROOT_DIR="${CHROOT_DIR:-/data/xz-run}"
    RBP_SRC="/data/rbp-audio-xz"
    [ -e "$RBP_SRC" ] || RBP_SRC="/data/rbp-audio"
else
    CHROOT_DIR="${CHROOT_DIR:-/data/rbx3-run}"
    RBP_SRC="/data/rbp-audio-rx3"
    [ -e "$RBP_SRC" ] || RBP_SRC="/data/rbp-audio"
fi
export CHROOT_DIR

if [ -z "$DUALBOOT_DEVICE" ] && [ -r /sys/firmware/devicetree/base/inmusic,product-code ]; then
    DUALBOOT_DEVICE=$(tr -d '\0\r\n' < /sys/firmware/devicetree/base/inmusic,product-code 2>/dev/null)
fi
[ -n "$DUALBOOT_DEVICE" ] || DUALBOOT_DEVICE="JP11"
export DUALBOOT_DEVICE

if [ -z "$DFB_ROTATE" ]; then
    VSZ=$(cat /sys/class/graphics/fb0/virtual_size 2>/dev/null)
    case "$VSZ" in
        1280,*) DFB_ROTATE="none" ;;
        *)      DFB_ROTATE="left" ;;
    esac
fi
export DFB_ROTATE
export DFB_CONVERT_32="${DFB_CONVERT_32:-1}"
export DFB_SCALE_MODE="${DFB_SCALE_MODE:-fit}"
export AUDIOSHIM_MIX_DECKS="${AUDIOSHIM_MIX_DECKS:-auto}"

# Stop Engine OS service and disk daemon (mandatory — releases audio, USB, controls)
systemctl stop engine.service edisksd.service 2>/dev/null
sleep 1

if [ "$DUALBOOT_DEVICE" = "JC11" ]; then
    [ -w /sys/bus/platform/devices/sd-mux/state ] && echo external > /sys/bus/platform/devices/sd-mux/state 2>/dev/null
    [ -w /sys/module/snd_usb_midi/parameters/midi_buffer_size ] && echo 65536 > /sys/module/snd_usb_midi/parameters/midi_buffer_size 2>/dev/null
fi

for p in $(ps w | awk '$0 ~ /[s]trace|[r]oot\/pdj\/[r]bp|[e]db_streamd|[g]dbserver/ {print $1}'); do
    kill -9 $p 2>/dev/null
done
sleep 1

# Ensure dev stubs, FIFOs, blocked /dev/mem, and Ethernet config
sh /data/fix-dev.sh "$CHROOT_DIR"

# Deploy binary
cp "$RBP_SRC" "$CHROOT_DIR/root/pdj/rbp"
chmod 755 "$CHROOT_DIR/root/pdj/rbp"

# Deploy updated knobshim2, audioshim, fbshim, and directfb fbdev module
cp /data/knobshim2.so "$CHROOT_DIR/root/pdj/knobshim.so"
cp /data/knobshim2.so "$CHROOT_DIR/usr/lib/knobshim.so"
chmod 755 "$CHROOT_DIR/usr/lib/knobshim.so" "$CHROOT_DIR/root/pdj/knobshim.so"

cp /data/audioshim.so "$CHROOT_DIR/root/pdj/audioshim.so"
cp /data/audioshim.so "$CHROOT_DIR/usr/lib/audioshim.so"
chmod 755 "$CHROOT_DIR/usr/lib/audioshim.so" "$CHROOT_DIR/root/pdj/audioshim.so"

cp /data/fbshim-tsc.so "$CHROOT_DIR/root/pdj/fbshim.so"
cp /data/fbshim-tsc.so "$CHROOT_DIR/usr/lib/fbshim.so"
chmod 755 "$CHROOT_DIR/usr/lib/fbshim.so" "$CHROOT_DIR/root/pdj/fbshim.so"

DFB_SYS_DIR=""
for d in "$CHROOT_DIR"/usr/lib/directfb-1.4-*/systems; do
    [ -d "$d" ] && DFB_SYS_DIR="$d" && break
done
if [ -z "$DFB_SYS_DIR" ]; then
    if [ "$DUALBOOT_MODEL" = "xz" ]; then
        DFB_SYS_DIR="$CHROOT_DIR/usr/lib/directfb-1.4-0/systems"
    else
        DFB_SYS_DIR="$CHROOT_DIR/usr/lib/directfb-1.4-6/systems"
    fi
    mkdir -p "$DFB_SYS_DIR"
fi
cp /data/libdirectfb_fbdev-rot16.so "$DFB_SYS_DIR/libdirectfb_fbdev.so"
chmod 755 "$DFB_SYS_DIR/libdirectfb_fbdev.so"

# Clean stale IPC/logs
rm -f /tmp/guard_LocalDBServer /tmp/req_LocalDBServer /tmp/knobshim.log /tmp/audioshim.log /tmp/dfbdig*.log /tmp/rot_surface.dump

# Ensure EDB daemon is running
export EDB_BIN=/usr/bin
nohup chroot "$CHROOT_DIR" /lib/ld-linux.so.3 /usr/bin/edb_streamd > /data/edb_d.log 2>&1 &
sleep 1

# Stop USB watcher during startup
sh /data/usb-watch.sh stop

RBP_NET_FLAG="-a"
case "${DUALBOOT_AUTOIP:-auto}" in
    1|yes|true) RBP_NET_FLAG="" ;;
    0|no|false) RBP_NET_FLAG="-a" ;;
    *)
        if ! ip -4 addr show dev eth0 2>/dev/null | grep -q 'inet ' && \
           ! ifconfig eth0 2>/dev/null | grep -q 'inet '; then
            RBP_NET_FLAG=""
        fi
        ;;
esac

# Start rbp cleanly inside chroot with native environment (no strace)
rm -f /data/rbp-p.log
nohup chroot "$CHROOT_DIR" env \
    DUALBOOT_MODEL="$DUALBOOT_MODEL" \
    DUALBOOT_DEVICE="$DUALBOOT_DEVICE" \
    DFB_ROTATE="$DFB_ROTATE" \
    DFB_CONVERT_32="$DFB_CONVERT_32" \
    DFB_SCALE_MODE="$DFB_SCALE_MODE" \
    AUDIOSHIM_MIX_DECKS="$AUDIOSHIM_MIX_DECKS" \
    JOG_VERBOSE="${JOG_VERBOSE:-1}" \
    TEMPO_VERBOSE="${TEMPO_VERBOSE:-1}" \
    LD_PRELOAD=/usr/lib/fbshim.so:/usr/lib/audioshim.so:/usr/lib/knobshim.so \
    /lib/ld-linux.so.3 /root/pdj/rbp $RBP_NET_FLAG </dev/null >/data/rbp-p.log 2>&1 &

echo "launched rbp ($DUALBOOT_MODEL/$DUALBOOT_DEVICE), waiting for initialization..."
for i in $(seq 1 30); do
  RBP=$(ps w | awk '/\/root\/pdj\/rbp/ && !/sh -c/ && !/strace/ && !/awk/ {print $1; exit}')
  if [ -n "$RBP" ] && ls -l /proc/$RBP/fd 2>/dev/null | grep -q udev_usb1; then
    echo "RBP=$RBP ready (udev_usb1 fd opened)"
    break
  fi
  sleep 0.5
done

# Start USB watcher once rbp is ready
CHROOT_DIR="$CHROOT_DIR" DUALBOOT_MODEL="$DUALBOOT_MODEL" sh /data/usb-watch.sh start
echo "--- knobshim log ---"
cat /tmp/knobshim.log 2>/dev/null
