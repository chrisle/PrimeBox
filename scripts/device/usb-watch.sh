#!/bin/sh
# =============================================================================
# usb-watch.sh — Storage hotplug watcher for Prime GO (JP11) & Prime 4 (JC11)
#
# - Prime GO (JP11): watches rear USB-A controllers (usb3/usb4 by default)
# - Prime 4  (JC11): watches all external USB ports (2 top, 2 rear), optional
#   internal SATA-USB bay, and the external SD card slot (device/type == SD),
#   while safely excluding root/system eMMC and host-mounted partitions.
#
# Usage:  sh /data/usb-watch.sh start|stop|status|run
# Env:    PRIMEBOX_DEVICE=JC11|JP11 (auto-detected from devicetree)
#         PRIMEBOX_MODEL=xz|rx3 (selects chroot mount path)
#         CHROOT_DIR=/data/xz-run|/data/rbx3-run
#         USBWATCH_MODE=auto|rear|all
#         USBWATCH_BUSES="3 4"
#         USBWATCH_POLL=1
# =============================================================================

if [ -n "${CHROOT_DIR:-}" ]; then
  CHROOT="$CHROOT_DIR"
elif [ "${PRIMEBOX_MODEL:-rx3}" = "xz" ] || { [ -d /data/xz-run/lib ] && [ ! -d /data/rbx3-run/lib ]; }; then
  CHROOT="/data/xz-run"
else
  CHROOT="/data/rbx3-run"
fi

MNT=/media/usb1/sda1
CH_MNT="${CH_MNT:-$CHROOT/media/usb1/sda1}"
FIFO=/tmp/udev_usb1
LOG=/data/usbwatch.log
PIDFILE=/tmp/usbwatch.pid
BUSES="${USBWATCH_BUSES:-3 4}"
POLL="${USBWATCH_POLL:-1}"
TIMEOUT=/data/timeout

log() { echo "$(date '+%F %T') $$ $*" >> "$LOG"; }

detect_mode() {
  if [ -n "$USBWATCH_MODE" ] && [ "$USBWATCH_MODE" != "auto" ]; then
    echo "$USBWATCH_MODE"
    return
  fi
  if [ "$USBWATCH_BUSES" = "all" ]; then
    echo "all"
    return
  fi
  dev="$PRIMEBOX_DEVICE"
  if [ -z "$dev" ] && [ -r /sys/firmware/devicetree/base/inmusic,product-code ]; then
    dev=$(tr -d '\0\r\n' < /sys/firmware/devicetree/base/inmusic,product-code 2>/dev/null)
  fi
  case "$dev" in
    JC11|jc11|prime4|PRIME4) echo "all" ;;
    *) echo "rear" ;;
  esac
}

WATCH_MODE=$(detect_mode)

# Check whether any partition of $1 is a core OS mount (/, /data, /boot)
is_system_disk() {
  d=$1
  awk -v d="$d" '$2 ~ /^(\/|\/data|\/boot|\/usr|\/var)$/ && $1 ~ ("^/dev/" d) { found=1 } END { exit !found }' /proc/mounts 2>/dev/null
}

# Locate external block device (returns block name like sda, sdb, mmcblk1)
find_storage_dev() {
  if [ "$WATCH_MODE" = "rear" ]; then
    for blk in /sys/block/sd*; do
      [ -e "$blk" ] || continue
      tgt=$(readlink "$blk" 2>/dev/null) || continue
      for b in $BUSES; do
        case "$tgt" in
          *"/usb$b/"*) echo "${blk##*/}"; return 0 ;;
        esac
      done
    done
    return 1
  fi

  # Prime 4 / all mode: scan all USB/SATA /dev/sd* and external SD /dev/mmcblk*
  for blk in /sys/block/sd*; do
    [ -e "$blk" ] || continue
    bname=${blk##*/}
    is_system_disk "$bname" && continue
    echo "$bname"
    return 0
  done

  for blk in /sys/block/mmcblk*; do
    [ -e "$blk" ] || continue
    bname=${blk##*/}
    case "$bname" in *boot*|*rpmb*) continue ;; esac
    is_system_disk "$bname" && continue
    dtype=$(tr -d '\0\r\n ' < "$blk/device/type" 2>/dev/null)
    if [ "$dtype" = "SD" ]; then
      echo "$bname"
      return 0
    fi
  done

  return 1
}

# --- wait for the first partition; fall back to whole-disk filesystem ------
find_partition() {
  dev=$1
  sep=""
  case "$dev" in
    mmcblk*|nvme*) sep="p" ;;
  esac
  i=0
  while [ $i -lt 40 ]; do                 # up to 4 s (0.1 s steps)
    [ -b "/dev/${dev}${sep}1" ] && { echo "${dev}${sep}1"; return 0; }
    i=$((i + 1)); sleep 0.1
  done
  if blkid "/dev/$dev" >/dev/null 2>&1; then echo "$dev"; return 0; fi
  return 1
}

# --- tell rbp about a storage event (FIFO; rbp keeps it open O_RDWR) --------
notify() {
  msg=$1
  if [ ! -p "$FIFO" ]; then
    log "notify: $FIFO missing (rbp down?) — skipping"
    return 1
  fi
  if [ -x "$TIMEOUT" ]; then
    "$TIMEOUT" 3 sh -c 'printf "%s" "$1" > "$2"' sh "$msg" "$FIFO" 2>/dev/null
  else
    timeout 3 sh -c 'printf "%s" "$1" > "$2"' sh "$msg" "$FIFO" 2>/dev/null
  fi
  if [ $? -eq 0 ]; then
    log "notify: $msg"
    return 0
  fi
  log "notify: FAILED to write '$msg' (rbp down?)"
  return 1
}

# --- mount + chroot bind + notify ------------------------------------------
attach() {
  dev=$1
  part=$(find_partition "$dev") || { log "attach: no usable partition on $dev"; return 1; }

  if mountpoint -q "$MNT"; then
    log "attach: $MNT already mounted (refreshing bind only)"
  else
    fstype=$(blkid -s TYPE -o value "/dev/$part" 2>/dev/null)
    [ -n "$fstype" ] || fstype=vfat
    mkdir -p "$MNT"
    case "$fstype" in
      vfat)    mount -t vfat -o flush,rw,noatime,shortname=mixed,dmask=000,fmask=000,codepage=437,iocharset=iso8859-1,usefree,utf8 "/dev/$part" "$MNT" ;;
      exfat)   mount -t exfat -o rw,noatime "/dev/$part" "$MNT" ;;
      hfsplus) mount -t hfsplus -o force,rw,noatime "/dev/$part" "$MNT" ;;
      *)       mount "/dev/$part" "$MNT" ;;
    esac
    rc=$?
    if [ $rc -ne 0 ]; then
      log "attach: mount /dev/$part -> $MNT failed rc=$rc"
      return 1
    fi
    log "attach: mounted /dev/$part ($fstype) -> $MNT"
  fi

  mkdir -p "$CH_MNT"
  if ! mountpoint -q "$CH_MNT"; then
    if ! mount --bind "$MNT" "$CH_MNT"; then
      log "attach: chroot bind $MNT -> $CH_MNT failed"
      return 1
    fi
    log "attach: chroot bind ok ($CH_MNT)"
  fi

  notify "umount $MNT"
  sleep 0.3
  notify "mount $MNT"
  log "attach: notified native mount $MNT"
  return 0
}

# --- notify rbp + release mounts ---------------------------------------------
detach() {
  log "detach: notifying rbp"
  notify "umount $MNT"
  sleep 1
  if mountpoint -q "$CH_MNT"; then umount -l "$CH_MNT"; log "detach: umount -l $CH_MNT"; fi
  if mountpoint -q "$MNT";    then umount -l "$MNT";    log "detach: umount -l $MNT";    fi
  rmdir "$CH_MNT" 2>/dev/null
  rmdir "$MNT" 2>/dev/null
}

rbp_pid() { ps w | awk '/\/root\/pdj\/rbp/ && !/sh -c/ && !/strace/ && !/awk/ {print $1; exit}'; }

run() {
  log "=== usb-watch run: mode=$WATCH_MODE buses=[$BUSES], poll ${POLL}s ==="
  cur=""
  last_rbp=$(rbp_pid)

  while :; do
    dev=$(find_storage_dev) || dev=""
    rbp=$(rbp_pid)

    if [ -n "$dev" ]; then
      if [ "$dev" != "$cur" ]; then
        [ -n "$cur" ] && detach
        log "attach: detected $dev (mode=$WATCH_MODE)"
        if attach "$dev"; then
          cur=$dev
        else
          cur=""
        fi
      elif [ -n "$rbp" ] && [ "$rbp" != "$last_rbp" ]; then
        log "attach: rbp restarted ($last_rbp -> $rbp), re-notifying mount"
        sleep 2
        notify "umount $MNT"
        sleep 0.3
        notify "mount $MNT"
      fi
    else
      if [ -n "$cur" ]; then
        detach
        cur=""
      fi
    fi
    last_rbp=$rbp
    sleep "$POLL"
  done
}

start() {
  if [ -f "$PIDFILE" ] && kill -0 "$(cat "$PIDFILE")" 2>/dev/null; then
    echo "already running (pid $(cat "$PIDFILE"))"
    return 0
  fi
  log "=== usb-watch start ==="
  nohup sh "$0" run >/dev/null 2>&1 &
  echo $! > "$PIDFILE"
  sleep 1
  echo "started pid $(cat "$PIDFILE")"
}

stop() {
  if [ -f "$PIDFILE" ] && kill -0 "$(cat "$PIDFILE")" 2>/dev/null; then
    kill "$(cat "$PIDFILE")" 2>/dev/null
    rm -f "$PIDFILE"
    echo "stopped"
  else
    echo "not running"
  fi
}

status() {
  echo "mode: $WATCH_MODE"
  echo "pid: $(cat "$PIDFILE" 2>/dev/null || echo none)"
  echo "storage dev: $(find_storage_dev || echo none)"
  echo "mounted: $(mountpoint -q "$MNT" && echo yes || echo no)"
  echo "chroot bind: $(mountpoint -q "$CH_MNT" && echo yes || echo no)"
  echo "--- log tail ---"
  tail -15 "$LOG" 2>/dev/null
}

case "$1" in
  start)  start ;;
  stop)   stop ;;
  status) status ;;
  run)    run ;;
  *) echo "usage: $0 start|stop|status"; exit 1 ;;
esac
