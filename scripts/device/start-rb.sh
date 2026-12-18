#!/bin/sh
# start-rb.sh — Launch Pioneer XDJ-XZ or XDJ-RX3 on Denon Prime 4 (JC11) or Prime GO (JP11)
# Usage: sh /data/start-rb.sh [--model=xz|rx3|auto]

for arg in "$@"; do
    case "$arg" in
        --model=*) PRIMEBOX_MODEL="${arg#*=}" ;;
        xz|rx3|auto) PRIMEBOX_MODEL="$arg" ;;
    esac
done

# 0. Select target Pioneer model (auto prefers xz if /data/xz-run exists, else rx3)
PRIMEBOX_MODEL="${PRIMEBOX_MODEL:-auto}"
if [ "$PRIMEBOX_MODEL" = "auto" ]; then
    if [ -x /data/xz-run/lib/ld-linux.so.3 ]; then
        PRIMEBOX_MODEL="xz"
    else
        PRIMEBOX_MODEL="rx3"
    fi
fi
export PRIMEBOX_MODEL

if [ "$PRIMEBOX_MODEL" = "xz" ]; then
    CHROOT_DIR="${CHROOT_DIR:-/data/xz-run}"
    RBP_SRC="/data/rbp-audio-xz"
    [ -e "$RBP_SRC" ] || RBP_SRC="/data/rbp-audio"
else
    CHROOT_DIR="${CHROOT_DIR:-/data/rbx3-run}"
    RBP_SRC="/data/rbp-audio-rx3"
    [ -e "$RBP_SRC" ] || RBP_SRC="/data/rbp-audio"
fi
export CHROOT_DIR

# Detect host hardware model from devicetree (overridable via PRIMEBOX_DEVICE)
if [ -z "$PRIMEBOX_DEVICE" ] && [ -r /sys/firmware/devicetree/base/inmusic,product-code ]; then
    PRIMEBOX_DEVICE=$(tr -d '\0\r\n' < /sys/firmware/devicetree/base/inmusic,product-code 2>/dev/null)
fi
[ -n "$PRIMEBOX_DEVICE" ] || PRIMEBOX_DEVICE="JP11"
export PRIMEBOX_DEVICE

# Determine display rotation dynamically from DFB_ROTATE / fb geometry / devicetree
if [ -z "$DFB_ROTATE" ]; then
    VSZ=$(cat /sys/class/graphics/fb0/virtual_size 2>/dev/null)
    case "$VSZ" in
        1280,*) DFB_ROTATE="none" ;;
        *)
            DT_ROT=$(od -An -td4 --endian=big /sys/firmware/devicetree/base/inmusic,panel-rotation 2>/dev/null | tr -d ' \n')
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

echo "DualBoot Engine Prime4 launcher: model=$PRIMEBOX_MODEL device=$PRIMEBOX_DEVICE chroot=$CHROOT_DIR rot=$DFB_ROTATE scale=$DFB_SCALE_MODE"

# 1. Stop Engine OS service and disk daemon (mandatory — releases audio, USB, controls)
systemctl stop engine.service edisksd.service 2>/dev/null
sleep 1

# Prime 4 (JC11) optional hardware tuning per Engine OS setup scripts
if [ "$PRIMEBOX_DEVICE" = "JC11" ]; then
    [ -w /sys/bus/platform/devices/sd-mux/state ] && echo external > /sys/bus/platform/devices/sd-mux/state 2>/dev/null
    [ -w /sys/module/snd_usb_midi/parameters/midi_buffer_size ] && echo 65536 > /sys/module/snd_usb_midi/parameters/midi_buffer_size 2>/dev/null
    [ -w /sys/class/misc/mali0/device/dvfs ] && echo 0 > /sys/class/misc/mali0/device/dvfs 2>/dev/null
fi

# 2. Kill any stale rb processes
for p in $(ps w | awk '$0 ~ /[s]trace|[r]oot\/pdj\/[r]bp|[e]db_streamd|[g]dbserver|[u]sb-watch/ {print $1}'); do
    kill -9 $p 2>/dev/null
done
sleep 1

# 3. Setup device binds, stubs, FIFOs, and Ethernet resolv/hosts inside active chroot
sh /data/fix-dev.sh "$CHROOT_DIR"

# 4. Deploy binary and shims
cp "$RBP_SRC" "$CHROOT_DIR/root/pdj/rbp"
chmod 755 "$CHROOT_DIR/root/pdj/rbp"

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
    if [ "$PRIMEBOX_MODEL" = "xz" ]; then
        DFB_SYS_DIR="$CHROOT_DIR/usr/lib/directfb-1.4-0/systems"
    else
        DFB_SYS_DIR="$CHROOT_DIR/usr/lib/directfb-1.4-6/systems"
    fi
    mkdir -p "$DFB_SYS_DIR"
fi
cp /data/libdirectfb_fbdev-rot16.so "$DFB_SYS_DIR/libdirectfb_fbdev.so"
chmod 755 "$DFB_SYS_DIR/libdirectfb_fbdev.so"

# 5. Clean stale IPC and logs
rm -f /tmp/guard_LocalDBServer /tmp/req_LocalDBServer /tmp/knobshim.log /tmp/audioshim.log /tmp/fbshim-tsc.log /tmp/dfbdig*.log /tmp/rot_surface.dump
rm -f /data/rbp-p.log

# 6. Start EDB daemon inside chroot
export EDB_BIN=/usr/bin
nohup chroot "$CHROOT_DIR" /lib/ld-linux.so.3 /usr/bin/edb_streamd > /data/edb_d.log 2>&1 &
sleep 1

# 7. Stop USB watcher during startup
sh /data/usb-watch.sh stop

# Decide Ethernet AutoIP (-a suppresses Pioneer eth0 AutoIP overwrite when host eth0 already has an IP)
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

# 8. Start rbp cleanly inside chroot
nohup chroot "$CHROOT_DIR" env \
    PRIMEBOX_MODEL="$PRIMEBOX_MODEL" \
    PRIMEBOX_DEVICE="$PRIMEBOX_DEVICE" \
    DFB_ROTATE="$DFB_ROTATE" \
    DFB_CONVERT_32="$DFB_CONVERT_32" \
    DFB_SCALE_MODE="$DFB_SCALE_MODE" \
    AUDIOSHIM_MIX_DECKS="$AUDIOSHIM_MIX_DECKS" \
    JOG_VERBOSE="${JOG_VERBOSE:-1}" \
    TEMPO_VERBOSE="${TEMPO_VERBOSE:-1}" \
    LD_PRELOAD=/usr/lib/fbshim.so:/usr/lib/audioshim.so:/usr/lib/knobshim.so \
    /lib/ld-linux.so.3 /root/pdj/rbp $RBP_NET_FLAG </dev/null >/data/rbp-p.log 2>&1 &

echo "launched rbp ($PRIMEBOX_MODEL/$PRIMEBOX_DEVICE), waiting for initialization..."
RBP=""
for i in $(seq 1 30); do
  RBP=$(ps w | awk '/\/root\/pdj\/rbp/ && !/sh -c/ && !/awk/ {print $1; exit}')
  if [ -n "$RBP" ] && ls -l /proc/$RBP/fd 2>/dev/null | grep -q udev_usb1; then
    echo "RBP=$RBP ready (udev_usb1 fd opened)"
    break
  fi
  sleep 0.5
done

# 9. Start USB watcher once rbp is ready
CHROOT_DIR="$CHROOT_DIR" PRIMEBOX_MODEL="$PRIMEBOX_MODEL" sh /data/usb-watch.sh start

# 10. Wait while rbp is running (so launcher doesn't redraw on top of rbp)
if [ -n "$RBP" ]; then
  while kill -0 $RBP 2>/dev/null; do
    sleep 2
  done
fi

# Cleanup on exit
sh /data/usb-watch.sh stop
for p in $(ps w | awk '$0 ~ /[r]oot\/pdj\/[r]bp|[e]db_streamd/ {print $1}'); do
    kill -9 $p 2>/dev/null
done
