#!/bin/sh
# /data/enginex/rkb/launch.sh — Foreground launcher for EngineX Dual OS Switch Mod (test-482-prime4)
# Supports unified Pioneer XDJ-XZ (v1.26) & XDJ-RX3 (v1.20) selection via PRIMEBOX_MODEL=xz|rx3|auto.
# Contract requirements:
#   - Regular executable file (chmod 0755), root-owned (0:0), NOT a symlink
#   - Stays in the foreground for the session duration
#   - Leaves stream-sync.service running when ENGINEX_RKB_MANAGED=1
#   - Lets enginex-rkb.service restore engine.service on exit

set -u

RKB_DIR="${ENGINEX_RKB_DIR:-/data/enginex/rkb}"
DATA_DIR="/data"

# Resolve asset from $RKB_DIR/assets first, falling back to /data
pick_asset() {
    if [ -e "$RKB_DIR/assets/$1" ]; then
        echo "$RKB_DIR/assets/$1"
    elif [ -e "$RKB_DIR/$1" ]; then
        echo "$RKB_DIR/$1"
    else
        echo "$DATA_DIR/$1"
    fi
}

# Target Pioneer model selection:
#   1. explicit PRIMEBOX_MODEL=xz|rx3 wins;
#   2. otherwise a model chosen in the Dual Boot Switch UI is read from
#      /run/enginex/rkb-model (written by dual-os-helper 1.1.0, tmpfs);
#   3. otherwise auto prefers XDJ-XZ if installed, else XDJ-RX3.
PRIMEBOX_MODEL="${PRIMEBOX_MODEL:-auto}"
MODEL_FILE="${ENGINEX_RKB_MODEL_FILE:-/run/enginex/rkb-model}"
if [ "$PRIMEBOX_MODEL" = "auto" ] && [ -f "$MODEL_FILE" ] && [ ! -L "$MODEL_FILE" ]; then
    REQ_MODEL=$(tr -d ' \t\r\n' < "$MODEL_FILE" 2>/dev/null || true)
    case "$REQ_MODEL" in
        rx3|xz) PRIMEBOX_MODEL="$REQ_MODEL" ;;
    esac
fi
if [ "$PRIMEBOX_MODEL" = "auto" ]; then
    if [ -x /data/xz-run/lib/ld-linux.so.3 ]; then
        PRIMEBOX_MODEL="xz"
    else
        PRIMEBOX_MODEL="rx3"
    fi
fi
export PRIMEBOX_MODEL

# Test/diagnostic hook: print the resolved model and stop before touching hardware.
if [ "${PRIMEBOX_MODEL_RESOLVE_ONLY:-0}" = "1" ]; then
    echo "$PRIMEBOX_MODEL"
    exit 0
fi

if [ "$PRIMEBOX_MODEL" = "xz" ]; then
    CHROOT_DIR="${CHROOT_DIR:-${XZ_RUN:-/data/xz-run}}"
    RBP_BIN=$(pick_asset rbp-audio-xz)
else
    CHROOT_DIR="${CHROOT_DIR:-${RBX3_RUN:-/data/rbx3-run}}"
    RBP_BIN=$(pick_asset rbp-audio-rx3)
fi
if [ ! -e "$RBP_BIN" ]; then
    RBP_BIN=$(pick_asset rbp-audio)
fi
export CHROOT_DIR

# Hardware detection (JC11 = Prime 4)
if [ -z "${PRIMEBOX_DEVICE:-}" ] && [ -r /sys/firmware/devicetree/base/inmusic,product-code ]; then
    PRIMEBOX_DEVICE=$(tr -d '\0\r\n' < /sys/firmware/devicetree/base/inmusic,product-code 2>/dev/null)
fi
[ -n "${PRIMEBOX_DEVICE:-}" ] || PRIMEBOX_DEVICE="JC11"
export PRIMEBOX_DEVICE

if [ -z "${DFB_ROTATE:-}" ]; then
    VSZ=$(cat /sys/class/graphics/fb0/virtual_size 2>/dev/null || true)
    case "$VSZ" in
        1280,*) DFB_ROTATE="none" ;;
        *)
            DT_ROT=$(od -An -td4 --endian=big /sys/firmware/devicetree/base/inmusic,panel-rotation 2>/dev/null | tr -d ' \n' || true)
            case "$DT_ROT" in
                0)   DFB_ROTATE="none" ;;
                180) DFB_ROTATE="180" ;;
                270) DFB_ROTATE="right" ;;
                *)   DFB_ROTATE="left" ;;
            esac
            ;;
    esac
fi
export DFB_ROTATE
export DFB_CONVERT_32="${DFB_CONVERT_32:-1}"
export DFB_SCALE_MODE="${DFB_SCALE_MODE:-fit}"
export AUDIOSHIM_MIX_DECKS="${AUDIOSHIM_MIX_DECKS:-auto}"
export USBWATCH_MODE="${USBWATCH_MODE:-all}"

echo "[primebox-enginex] starting launch.sh (managed=${ENGINEX_RKB_MANAGED:-0}, model=$PRIMEBOX_MODEL, device=$PRIMEBOX_DEVICE, chroot=$CHROOT_DIR, rot=$DFB_ROTATE, scale=$DFB_SCALE_MODE)"

# If launched manually outside enginex-rkb.service, stop engine.service;
# when managed by Dual OS Switch (ENGINEX_RKB_MANAGED=1), enginex-rkb.service handles engine.service
# and stream-sync.service MUST stay running so Web Console :8080 can Return to Engine OS.
if [ "${ENGINEX_RKB_MANAGED:-0}" != "1" ]; then
    systemctl stop engine.service 2>/dev/null || true
fi
systemctl stop edisksd.service 2>/dev/null || true
sleep 1

# Prime 4 hardware preparation
if [ "$PRIMEBOX_DEVICE" = "JC11" ]; then
    [ -w /sys/bus/platform/devices/sd-mux/state ] && echo external > /sys/bus/platform/devices/sd-mux/state 2>/dev/null || true
    [ -w /sys/module/snd_usb_midi/parameters/midi_buffer_size ] && echo 65536 > /sys/module/snd_usb_midi/parameters/midi_buffer_size 2>/dev/null || true
    [ -w /sys/class/misc/mali0/device/dvfs ] && echo 0 > /sys/class/misc/mali0/device/dvfs 2>/dev/null || true
fi

# Kill any stale DualBoot Engine Prime4 processes from an interrupted run
for p in $(ps w | awk '$0 ~ /[r]oot\/pdj\/[r]bp|[e]db_streamd|[u]sb-watch/ {print $1}'); do
    kill -9 "$p" 2>/dev/null || true
done

FIX_DEV=$(pick_asset fix-dev.sh)
USB_WATCH=$(pick_asset usb-watch.sh)
KNOB_SO=$(pick_asset knobshim2.so)
AUDIO_SO=$(pick_asset audioshim.so)
FB_SO=$(pick_asset fbshim-tsc.so)
DFB_SO=$(pick_asset libdirectfb_fbdev-rot16.so)

for req in "$FIX_DEV" "$USB_WATCH" "$RBP_BIN" "$KNOB_SO" "$AUDIO_SO" "$FB_SO" "$DFB_SO"; do
    if [ ! -e "$req" ]; then
        echo "[primebox-enginex] ERROR: missing required runtime asset: $req" >&2
        exit 1
    fi
done

if [ ! -d "$CHROOT_DIR/lib" ] || [ ! -x "$CHROOT_DIR/lib/ld-linux.so.3" ]; then
    echo "[primebox-enginex] ERROR: missing soft-float chroot for model=$PRIMEBOX_MODEL at $CHROOT_DIR" >&2
    exit 1
fi

sh "$FIX_DEV" "$CHROOT_DIR"

cp "$RBP_BIN" "$CHROOT_DIR/root/pdj/rbp"
chmod 755 "$CHROOT_DIR/root/pdj/rbp"

cp "$KNOB_SO" "$CHROOT_DIR/root/pdj/knobshim.so"
cp "$KNOB_SO" "$CHROOT_DIR/usr/lib/knobshim.so"
chmod 755 "$CHROOT_DIR/root/pdj/knobshim.so" "$CHROOT_DIR/usr/lib/knobshim.so"

cp "$AUDIO_SO" "$CHROOT_DIR/root/pdj/audioshim.so"
cp "$AUDIO_SO" "$CHROOT_DIR/usr/lib/audioshim.so"
chmod 755 "$CHROOT_DIR/root/pdj/audioshim.so" "$CHROOT_DIR/usr/lib/audioshim.so"

cp "$FB_SO" "$CHROOT_DIR/root/pdj/fbshim.so"
cp "$FB_SO" "$CHROOT_DIR/usr/lib/fbshim.so"
chmod 755 "$CHROOT_DIR/root/pdj/fbshim.so" "$CHROOT_DIR/usr/lib/fbshim.so"

DFB_SYS_DIR=""
for d in "$CHROOT_DIR"/usr/lib/directfb-1.4-*/systems; do
    [ -d "$d" ] && DFB_SYS_DIR="$d" && break
done
if [ -z "$DFB_SYS_DIR" ]; then
    if [ "$PRIMEBOX_MODEL" = "xz" ]; then
        DFB_SYS_DIR="$CHROOT_DIR/usr/lib/directfb-1.4-0/systems"
    else
        DFB_SYS_DIR="$CHROOT_DIR/usr/lib/directfb-1.4-6/systems"
    fi
    mkdir -p "$DFB_SYS_DIR"
fi
cp "$DFB_SO" "$DFB_SYS_DIR/libdirectfb_fbdev.so"
chmod 755 "$DFB_SYS_DIR/libdirectfb_fbdev.so"

rm -f /tmp/guard_LocalDBServer /tmp/req_LocalDBServer /tmp/knobshim.log /tmp/audioshim.log /tmp/fbshim-tsc.log /tmp/dfbdig*.log /tmp/rot_surface.dump
rm -f /data/rbp-p.log /data/edb_d.log

export EDB_BIN=/usr/bin
chroot "$CHROOT_DIR" /lib/ld-linux.so.3 /usr/bin/edb_streamd >/data/edb_d.log 2>&1 &
EDB_PID=$!
sleep 1

sh "$USB_WATCH" stop >/dev/null 2>&1 || true

RBP_PID=""
STOPPING=0

cleanup() {
    STOPPING=1
    echo "[primebox-enginex] shutting down..."
    sh "$USB_WATCH" stop >/dev/null 2>&1 || true
    if [ -n "$RBP_PID" ] && kill -0 "$RBP_PID" 2>/dev/null; then
        kill -TERM "$RBP_PID" 2>/dev/null || true
        for _ in 1 2 3 4 5 6; do
            kill -0 "$RBP_PID" 2>/dev/null || break
            sleep 0.5
        done
        kill -9 "$RBP_PID" 2>/dev/null || true
    fi
    if [ -n "${EDB_PID:-}" ] && kill -0 "$EDB_PID" 2>/dev/null; then
        kill -TERM "$EDB_PID" 2>/dev/null || true
        sleep 0.5
        kill -9 "$EDB_PID" 2>/dev/null || true
    fi
    for p in $(ps w | awk '$0 ~ /[r]oot\/pdj\/[r]bp|[e]db_streamd/ {print $1}'); do
        kill -9 "$p" 2>/dev/null || true
    done
    mountpoint -q "$CHROOT_DIR/media/usb1/sda1" && umount -l "$CHROOT_DIR/media/usb1/sda1" 2>/dev/null || true
    mountpoint -q /media/usb1/sda1 && umount -l /media/usb1/sda1 2>/dev/null || true
    systemctl start edisksd.service 2>/dev/null || true
}

trap 'cleanup; exit 0' TERM INT
trap 'cleanup' EXIT

# Ethernet (eth0): preserve EngineX Web Console :8080 / DHCP / Internet IP when configured (-a),
# or allow Pioneer AutoIP when PRIMEBOX_AUTOIP=1 or eth0 has no IPv4 address.
RBP_NET_FLAG="-a"
case "${PRIMEBOX_AUTOIP:-auto}" in
    1|yes|true) RBP_NET_FLAG="" ;;
    0|no|false) RBP_NET_FLAG="-a" ;;
    *)
        if ! ip -4 addr show dev eth0 2>/dev/null | grep -q 'inet ' && \
           ! ifconfig eth0 2>/dev/null | grep -q 'inet '; then
            RBP_NET_FLAG=""
        fi
        ;;
esac

chroot "$CHROOT_DIR" env \
    PRIMEBOX_MODEL="$PRIMEBOX_MODEL" \
    PRIMEBOX_DEVICE="$PRIMEBOX_DEVICE" \
    DFB_ROTATE="$DFB_ROTATE" \
    DFB_CONVERT_32="$DFB_CONVERT_32" \
    DFB_SCALE_MODE="$DFB_SCALE_MODE" \
    AUDIOSHIM_MIX_DECKS="$AUDIOSHIM_MIX_DECKS" \
    JOG_PPR="${JOG_PPR:-512}" \
    JOG_VERBOSE="${JOG_VERBOSE:-0}" \
    TEMPO_VERBOSE="${TEMPO_VERBOSE:-0}" \
    TOUCH_VERBOSE="${TOUCH_VERBOSE:-0}" \
    LD_PRELOAD=/usr/lib/fbshim.so:/usr/lib/audioshim.so:/usr/lib/knobshim.so \
    /lib/ld-linux.so.3 /root/pdj/rbp $RBP_NET_FLAG </dev/null >/data/rbp-p.log 2>&1 &
RBP_PID=$!

# Wait briefly for udev_usb1 FIFO to open, then start usb-watch
for _ in $(seq 1 30); do
    kill -0 "$RBP_PID" 2>/dev/null || break
    if ls -l "/proc/$RBP_PID/fd" 2>/dev/null | grep -q udev_usb1; then
        break
    fi
    sleep 0.5
done

if kill -0 "$RBP_PID" 2>/dev/null; then
    sh "$USB_WATCH" start >/dev/null 2>&1 || true
fi

# Foreground wait while rbp stays alive
RC=0
wait "$RBP_PID" || RC=$?
if [ "$STOPPING" -eq 1 ]; then
    RC=0
fi
exit "$RC"
