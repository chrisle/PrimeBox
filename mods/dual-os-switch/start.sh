#!/bin/sh
# Dual OS Switch official Mod lifecycle (BusyBox sh), zero interpreter needed:
# picks the static Go helper binary matching `uname -m`.
set -eu
cd -- "$(dirname -- "$0")"
state=${ENGINEX_MOD_STATE:-/data/enginex/mods-state}/dual-os-switch
machine=$(uname -m)
case "$machine" in
    aarch64|arm64) bin=bin/dual-os-helper-arm64 ;;
    arm*|armv7*|armv8l|armhf) bin=bin/dual-os-helper-armv7 ;;
    *) echo "Unsupported CPU architecture ($machine); expected armv7l or aarch64 in $PWD/bin." >&2; exit 1 ;;
esac
chmod 755 "$bin" 2>/dev/null || true
[ -x "$bin" ] || { echo "Missing or non-executable binary: $PWD/$bin" >&2; exit 1; }
bin=$PWD/$bin
case "${1:-serve}" in
    serve)
        exec "$bin" serve
        ;;
    start|enable|install)
        mkdir -p "$state"
        if ! "$bin" health-once >/dev/null 2>&1; then
            nohup "$bin" serve >"$state/helper.log" 2>&1 &
            echo "$!" >"$state/helper.pid"
        fi
        "$bin" health || {
            "$bin" stop || true
            echo "ERROR: dual-os-helper failed to start. Check $state/helper.log" >&2
            exit 1
        }
        ;;
    stop|disable|uninstall)
        "$bin" stop
        ;;
    *)
        echo 'Usage: start.sh [start|stop|serve]' >&2
        exit 2
        ;;
esac
