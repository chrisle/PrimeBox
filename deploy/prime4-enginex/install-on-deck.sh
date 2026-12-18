#!/bin/sh
# Installs DualBoot Engine Prime4 into /data/enginex/rkb/ with exact Dual OS Switch Mod permissions & ownership.
# Can be run directly on the Prime 4 (over SSH) or remotely:
#   On deck:   sh install-on-deck.sh
#   From PC:   sh install-on-deck.sh root@<PRIME4_IP>
set -eu

SELF_DIR="$(cd "$(dirname "$0")" && pwd)"
RKB_SRC="$SELF_DIR"
[ -d "$SELF_DIR/rkb" ] && RKB_SRC="$SELF_DIR/rkb"
RKB_TARGET="/data/enginex/rkb"

if [ "${1:-}" != "" ]; then
  REMOTE="$1"
  echo "[primebox] Deploying $RKB_SRC to $REMOTE:$RKB_TARGET ..."
  ssh "$REMOTE" "mkdir -p '$RKB_TARGET/assets' && chown 0:0 '$RKB_TARGET' '$RKB_TARGET/assets' && chmod 0755 '$RKB_TARGET' '$RKB_TARGET/assets'"
  scp -p "$RKB_SRC/launch.sh" "$RKB_SRC/stop.sh" "$RKB_SRC/meta.json" "$RKB_SRC/profile" "$REMOTE:$RKB_TARGET/"
  if [ -d "$RKB_SRC/assets" ]; then
    scp -p "$RKB_SRC/assets/"* "$REMOTE:$RKB_TARGET/assets/"
  fi
  if [ -d "$SELF_DIR/rbx3-run" ]; then
    echo "[primebox] Syncing rbx3-run -> $REMOTE:/data/rbx3-run ..."
    ssh "$REMOTE" "mkdir -p /data/rbx3-run"
    scp -rp "$SELF_DIR/rbx3-run/." "$REMOTE:/data/rbx3-run/"
  fi
  ssh "$REMOTE" "chown -R 0:0 '$RKB_TARGET' && chmod 0755 '$RKB_TARGET' '$RKB_TARGET/assets' '$RKB_TARGET/launch.sh' '$RKB_TARGET/stop.sh' && chmod 0644 '$RKB_TARGET/meta.json' '$RKB_TARGET/profile' && chmod 0755 '$RKB_TARGET/assets/'* 2>/dev/null || true; enginex-rkb-switch validate || true"
  echo "[primebox] Done! Open EngineX Web Console http://<deck-ip>:8080 -> Dual OS Switch (or Control Center -> Dual OS)."
  exit 0
fi

# Local execution on deck
mkdir -p "$RKB_TARGET/assets"
chown 0:0 "$RKB_TARGET" "$RKB_TARGET/assets"
chmod 0755 "$RKB_TARGET" "$RKB_TARGET/assets"

for f in launch.sh stop.sh meta.json profile; do
  rm -f "$RKB_TARGET/$f"
  cp "$RKB_SRC/$f" "$RKB_TARGET/$f"
  chown 0:0 "$RKB_TARGET/$f"
done
chmod 0755 "$RKB_TARGET/launch.sh" "$RKB_TARGET/stop.sh"
chmod 0644 "$RKB_TARGET/meta.json" "$RKB_TARGET/profile"

if [ -d "$RKB_SRC/assets" ]; then
  cp -f "$RKB_SRC/assets/"* "$RKB_TARGET/assets/" 2>/dev/null || true
  chown 0:0 "$RKB_TARGET/assets/"* 2>/dev/null || true
  chmod 0755 "$RKB_TARGET/assets/"* 2>/dev/null || true
fi

if [ -d "$SELF_DIR/rbx3-run" ]; then
  mkdir -p /data/rbx3-run
  cp -a "$SELF_DIR/rbx3-run/." /data/rbx3-run/
  chown -R 0:0 /data/rbx3-run
fi

if command -v enginex-rkb-switch >/dev/null 2>&1; then
  enginex-rkb-switch validate || true
fi
echo "[primebox] Installed into $RKB_TARGET cleanly."
