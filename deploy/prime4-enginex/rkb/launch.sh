#!/bin/sh
# /data/enginex/rkb/launch.sh — Foreground launcher for EngineX Dual OS Switch Mod (test-482-prime4)
# Contract requirements:
#   - Regular executable file (chmod 0755), root-owned (0:0), NOT a symlink
#   - Stays in the foreground for the session duration
#   - Leaves stream-sync.service running when ENGINEX_RKB_MANAGED=1
#   - Lets enginex-rkb.service restore engine.service on exit

set -u

RKB_DIR="${ENGINEX_RKB_DIR:-/data/enginex/rkb}"
RBX3_RUN="${RBX3_RUN:-/data/rbx3-run}"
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
export USBWATCH_MODE="${USBWATCH_MODE:-all}"

echo "[primebox-enginex] starting launch.sh (managed=${ENGINEX_RKB_MANAGED:-0}, device=$PRIMEBOX_DEVICE, rot=$DFB_ROTATE)"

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

# Kill any stale PrimeBox processes from an interrupted run
for p in $(ps w | awk '$0 ~ /[r]oot\/pdj\/[r]bp|[e]db_streamd|[u]sb-watch/ {print $1}'); do
    kill -9 "$p" 2>/dev/null || true
done

FIX_DEV=$(pick_asset fix-dev.sh)
USB_WATCH=$(pick_asset usb-watch.sh)
RBP_BIN=$(pick_asset rbp-audio)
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

if [ ! -d "$RBX3_RUN/lib" ] || [ ! -x "$RBX3_RUN/lib/ld-linux.so.3" ]; then
    echo "[primebox-enginex] ERROR: missing XDJ-RX3 soft-float chroot at $RBX3_RUN" >&2
    exit 1
fi

sh "$FIX_DEV"

cp "$RBP_BIN" "$RBX3_RUN/root/pdj/rbp"
chmod 755 "$RBX3_RUN/root/pdj/rbp"

cp "$KNOB_SO" "$RBX3_RUN/root/pdj/knobshim.so"
cp "$KNOB_SO" "$RBX3_RUN/usr/lib/knobshim.so"
chmod 755 "$RBX3_RUN/root/pdj/knobshim.so" "$RBX3_RUN/usr/lib/knobshim.so"

cp "$AUDIO_SO" "$RBX3_RUN/root/pdj/audioshim.so"
cp "$AUDIO_SO" "$RBX3_RUN/usr/lib/audioshim.so"
chmod 755 "$RBX3_RUN/root/pdj/audioshim.so" "$RBX3_RUN/usr/lib/audioshim.so"

cp "$FB_SO" "$RBX3_RUN/root/pdj/fbshim.so"
cp "$FB_SO" "$RBX3_RUN/usr/lib/fbshim.so"
chmod 755 "$RBX3_RUN/root/pdj/fbshim.so" "$RBX3_RUN/usr/lib/fbshim.so"

cp "$DFB_SO" "$RBX3_RUN/usr/lib/directfb-1.4-6/systems/libdirectfb_fbdev.so"
chmod 755 "$RBX3_RUN/usr/lib/directfb-1.4-6/systems/libdirectfb_fbdev.so"

rm -f /tmp/guard_LocalDBServer /tmp/req_LocalDBServer /tmp/knobshim.log /tmp/audioshim.log /tmp/dfbdig*.log /tmp/rot_surface.dump
rm -f /data/rbp-p.log /data/edb_d.log

export EDB_BIN=/usr/bin
chroot "$RBX3_RUN" /lib/ld-linux.so.3 /usr/bin/edb_streamd >/data/edb_d.log 2>&1 &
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
    mountpoint -q "$RBX3_RUN/media/usb1/sda1" && umount -l "$RBX3_RUN/media/usb1/sda1" 2>/dev/null || true
    mountpoint -q /media/usb1/sda1 && umount -l /media/usb1/sda1 2>/dev/null || true
    systemctl start edisksd.service 2>/dev/null || true
}

trap 'cleanup; exit 0' TERM INT
trap 'cleanup' EXIT

chroot "$RBX3_RUN" env \
    PRIMEBOX_DEVICE="$PRIMEBOX_DEVICE" \
    DFB_ROTATE="$DFB_ROTATE" \
    DFB_CONVERT_32="$DFB_CONVERT_32" \
    JOG_PPR="${JOG_PPR:-512}" \
    JOG_VERBOSE="${JOG_VERBOSE:-0}" \
    TEMPO_VERBOSE="${TEMPO_VERBOSE:-0}" \
    LD_PRELOAD=/usr/lib/fbshim.so:/usr/lib/audioshim.so:/usr/lib/knobshim.so \
    /lib/ld-linux.so.3 /root/pdj/rbp -a </dev/null >/data/rbp-p.log 2>&1 &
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
