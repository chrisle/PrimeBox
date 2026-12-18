#!/usr/bin/env bash
# =============================================================================
# build-enginex-prime4.sh — Single-command builder for Denon Prime 4 (JC11)
# compatible with EngineX OS test-482-prime4 & Dual Boot Switch Mod (1.1.0)
#
# Target EngineX release & assets:
#   - PRIME4-5.4.0.3-EngineX-OS-Denon-PRIME-4-JC11-Update.img
#   - dual-os-switch-1.1.0.tar.gz (Control Center + Web Console :8080 switcher;
#     choose EngineX OS / XDJ-RX3 / XDJ-XZ)
#
# Workflow:
#   1) One-time root setup on Ubuntu (installs ONLY missing tools, prepares
#      offline Cargo + DirectFB cache; add --fetch-enginex to also download &
#      SHA256-verify the EngineX test-482-prime4 .img and dual-os-switch mod):
#        sudo ./scripts/build-enginex-prime4.sh --install-deps
#        sudo ./scripts/build-enginex-prime4.sh --install-deps --fetch-enginex
#
#   2) Isolated / non-root build in one command:
#        ./scripts/build-enginex-prime4.sh
#
# Options:
#   --install-deps       Install only missing Ubuntu dependencies (needs root)
#   --fetch-enginex      Download & SHA256-verify EngineX test-482-prime4 assets
#   --fetch-mod-only     Stage only dual-os-switch-1.1.0.tar.gz (local build
#                        from ./scripts/build-dual-os-switch.sh is preferred)
#   --check              Verify Ubuntu deps only
#   --no-install         Do not run apt-get even if root
#   --rx3=PATH           Path to extracted XDJ-RX3 rootfs
#   --xz=PATH            Path to extracted XDJ-XZ rootfs
#   --upd=PATH           Path to XDJ-RX3 .UPD firmware
#   --upd-xz=PATH        Path to XDJ-XZ .UPD firmware
#   --key=PATH           Path to keys/aes256.key
#   --key-xz=PATH        Path to keys/xz-aes256.key
#   --directfb-src=PATH  Path to DirectFB 1.4.16 source
#   --skip-directfb      Skip building DirectFB module
#   -h, --help           Show help
# =============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
CACHE_DIR="$REPO_ROOT/.cache"
ENGINEX_CACHE="$CACHE_DIR/enginex-test-482"

REL_BASE="https://github.com/Cd1s/EngineX-OS/releases/download/test-482-prime4"
IMG_NAME="PRIME4-5.4.0.3-EngineX-OS-Denon-PRIME-4-JC11-Update.img"
IMG_SHA256="574cf7d7698029efcff628c736d04bb3704373457d7bf56ffeed22c864fe3202"
MOD_NAME="dual-os-switch-1.1.0.tar.gz"
# Empty: 1.1.0 is built reproducibly in this repository by
# ./scripts/build-dual-os-switch.sh. Set a SHA-256 here only when an official
# EngineX release asset exists, so a remote download can be verified.
MOD_SHA256=""

MODE="build"
FETCH_IMG=0
FETCH_MOD=0
PASS_ARGS=()

for arg in "$@"; do
  case "$arg" in
    --install-deps)   MODE="install-deps"; PASS_ARGS+=("$arg") ;;
    --check)          MODE="check"; PASS_ARGS+=("$arg") ;;
    --fetch-enginex)  FETCH_IMG=1; FETCH_MOD=1 ;;
    --fetch-mod-only) FETCH_MOD=1 ;;
    --no-install|--skip-directfb|--rx3=*|--xz=*|--upd=*|--upd-xz=*|--key=*|--key-xz=*|--directfb-src=*)
      PASS_ARGS+=("$arg")
      ;;
    -h|--help)
      sed -n '2,35p' "$0" | sed 's/^# \?//'
      exit 0
      ;;
    *)
      echo "Unknown option: $arg" >&2
      exit 2
      ;;
  esac
done

log()  { printf '[dualboot-enginex] %s\n' "$*"; }
warn() { printf '[dualboot-enginex][WARN] %s\n' "$*" >&2; }
err()  { printf '[dualboot-enginex][ERROR] %s\n' "$*" >&2; }

fetch_and_verify() {
  local filename="$1"
  local expected_sha="$2"
  local url="$REL_BASE/$filename"
  local dest="$ENGINEX_CACHE/$filename"

  mkdir -p "$ENGINEX_CACHE"
  if [ -f "$dest" ]; then
    local got
    got="$(sha256sum "$dest" | awk '{print $1}')"
    if [ "$got" = "$expected_sha" ]; then
      log "Cached & verified: $filename ($got)"
      return 0
    fi
    warn "Checksum mismatch for cached $filename; re-downloading..."
    rm -f "$dest"
  fi

  command -v curl >/dev/null 2>&1 || { err "curl is required for --fetch-enginex"; exit 1; }
  log "Downloading $url ..."
  curl -fsSL "$url" -o "$dest.tmp"
  local got
  got="$(sha256sum "$dest.tmp" | awk '{print $1}')"
  if [ "$got" != "$expected_sha" ]; then
    rm -f "$dest.tmp"
    err "SHA-256 verification failed for $filename (got $got, expected $expected_sha)"
    exit 1
  fi
  mv "$dest.tmp" "$dest"
  chmod 0644 "$dest"
  log "Verified SHA-256: $filename"
}

if [ "$MODE" = "check" ]; then
  exec "$SCRIPT_DIR/build-dualboot-prime4.sh" --check
fi

stage_local_mod() {
  local dest="$ENGINEX_CACHE/$MOD_NAME"
  mkdir -p "$ENGINEX_CACHE"
  if [ -f "$dest" ]; then
    log "Cached Mod: $MOD_NAME ($(sha256sum "$dest" | awk '{print $1}'))"
    return 0
  fi
  if [ -f "$REPO_ROOT/$MOD_NAME" ]; then
    cp -f "$REPO_ROOT/$MOD_NAME" "$dest"
    chmod 0644 "$dest"
    log "Staged local build: $MOD_NAME ($(sha256sum "$dest" | awk '{print $1}'))"
    return 0
  fi
  if [ -z "$MOD_SHA256" ]; then
    err "Missing $MOD_NAME: run ./scripts/build-dual-os-switch.sh first (no pinned remote SHA for 1.1.0)"
    exit 1
  fi
  fetch_and_verify "$MOD_NAME" "$MOD_SHA256"
}

if [ "$FETCH_MOD" -eq 1 ]; then
  stage_local_mod
fi
if [ "$FETCH_IMG" -eq 1 ]; then
  fetch_and_verify "$IMG_NAME" "$IMG_SHA256"
fi

if [ "$MODE" = "install-deps" ]; then
  "$SCRIPT_DIR/build-dualboot-prime4.sh" --install-deps --target=prime4 ${PASS_ARGS[@]+"${PASS_ARGS[@]}"}
  log "EngineX Dual OS Switch setup complete. Build offline/isolated with:"
  log "  ./scripts/build-enginex-prime4.sh"
  exit 0
fi

# 1. Run core DualBoot Engine Prime4 build for Denon Prime 4 (JC11)
"$SCRIPT_DIR/build-dualboot-prime4.sh" --target=prime4 ${PASS_ARGS[@]+"${PASS_ARGS[@]}"}

# 2. Assemble strict Dual OS Switch /data/enginex/rkb bundle
OUT_DIR="$REPO_ROOT/deploy/prime4-enginex"
RKB_OUT="$OUT_DIR/rkb"
SRC_TMPL="$REPO_ROOT/scripts/device/enginex-rkb"
PRIME4_DEPLOY="$REPO_ROOT/deploy/prime4"

rm -rf "$RKB_OUT"
mkdir -p "$RKB_OUT/assets"

# Copy regular files cleanly (NO symlinks allowed by dual-os-helper validateRegularExec)
install -m 0755 "$SRC_TMPL/launch.sh" "$RKB_OUT/launch.sh"
install -m 0755 "$SRC_TMPL/stop.sh" "$RKB_OUT/stop.sh"
install -m 0644 "$SRC_TMPL/meta.json" "$RKB_OUT/meta.json"
install -m 0644 "$SRC_TMPL/profile" "$RKB_OUT/profile"
install -m 0755 "$SRC_TMPL/install-on-deck.sh" "$OUT_DIR/install-on-deck.sh"

# Copy runtime assets built for Prime 4 (supports both XDJ-XZ & XDJ-RX3)
for f in fix-dev.sh usb-watch.sh seqinject2 udplog knobshim2.so audioshim.so fbshim-tsc.so crashcatch.so rbp-audio rbp-audio-rx3 rbp-audio-xz libdirectfb_fbdev-rot16.so; do
  if [ -e "$PRIME4_DEPLOY/$f" ]; then
    install -m 0755 "$PRIME4_DEPLOY/$f" "$RKB_OUT/assets/$f"
  fi
done

# Link/copy cached EngineX release files if downloaded
if [ -d "$ENGINEX_CACHE" ]; then
  mkdir -p "$OUT_DIR/enginex-release"
  for f in "$MOD_NAME" "$IMG_NAME"; do
    if [ -f "$ENGINEX_CACHE/$f" ]; then
      cp -f "$ENGINEX_CACHE/$f" "$OUT_DIR/enginex-release/$f"
    fi
  done
fi

# 3. Validate Dual OS Switch contract locally
log "Validating Dual OS Switch (test-482-prime4) runtime contract..."
for req in launch.sh stop.sh meta.json profile; do
  p="$RKB_OUT/$req"
  [ ! -L "$p" ] && [ -f "$p" ] || { err "Contract violation: $p must be a regular non-symlink file"; exit 1; }
done
[ -x "$RKB_OUT/launch.sh" ] || { err "Contract violation: launch.sh not executable"; exit 1; }
[ -x "$RKB_OUT/stop.sh" ]   || { err "Contract violation: stop.sh not executable"; exit 1; }
python3 - "$RKB_OUT/meta.json" <<'PY'
import json, os, sys
p = sys.argv[1]
assert os.path.getsize(p) <= 4096, "meta.json exceeds 4096 bytes"
d = json.load(open(p))
assert d.get("target") in ("dualboot", "cdj3000", "xdj-az", "xdj-rx3", "rkb"), f"invalid target: {d}"
assert isinstance(d.get("name"), str) and len(d["name"]) > 0, "missing name"
models = d.get("models", [])
assert isinstance(models, list), "models must be a list"
assert all(isinstance(m, dict) and m.get("id") in ("rx3", "xz") for m in models), f"invalid models: {models}"
print(f"  [OK] meta.json verified: target={d['target']} name={d['name']!r}")
PY

# Verify no forbidden overrides exist in profile
if grep -qE '^(PATH|ENGINEX_RKB_MANAGED)=' "$RKB_OUT/profile"; then
  err "Contract violation: profile must not override PATH or ENGINEX_RKB_MANAGED"
  exit 1
fi

# Verify no group/world write bits on runtime directory or hooks
chmod 0755 "$RKB_OUT" "$RKB_OUT/assets"

# 4. Create root-owned reproducible tarball for easy deck installation
TAR_OUT="$OUT_DIR/prime4-enginex-rkb.tar.gz"
tar --owner=0 --group=0 --numeric-owner -czf "$TAR_OUT" -C "$RKB_OUT" .
chmod 0644 "$TAR_OUT"

# 5. Package /data/rbx3-run and /data/xz-run rootfs tarballs when extracted rootfs trees are present
ROOTFS_RX3_TAR="$OUT_DIR/rbx3-run.tar.gz"
ROOTFS_XZ_TAR="$OUT_DIR/xz-run.tar.gz"
RX3_CANDIDATE=""
XZ_CANDIDATE=""
for p in "$@"; do
  case "$p" in
    --rx3=*) RX3_CANDIDATE="${p#*=}" ;;
    --xz=*)  XZ_CANDIDATE="${p#*=}" ;;
  esac
done
if [ -z "$RX3_CANDIDATE" ] && [ -f "$REPO_ROOT/extracted/XDJRX3-rootfs/lib/libc.so.6" ]; then
  RX3_CANDIDATE="$REPO_ROOT/extracted/XDJRX3-rootfs"
fi
if [ -z "$XZ_CANDIDATE" ] && [ -f "$REPO_ROOT/extracted/XDJXZ-rootfs/lib/libc.so.6" ]; then
  XZ_CANDIDATE="$REPO_ROOT/extracted/XDJXZ-rootfs"
fi
if [ -n "$RX3_CANDIDATE" ] && [ -f "$RX3_CANDIDATE/lib/libc.so.6" ] && [ -f "$RX3_CANDIDATE/root/pdj/rbp" ]; then
  log "Packaging /data/rbx3-run rootfs tarball -> $ROOTFS_RX3_TAR ..."
  tar --owner=0 --group=0 --numeric-owner -czf "$ROOTFS_RX3_TAR.tmp" -C "$RX3_CANDIDATE" .
  mv -f "$ROOTFS_RX3_TAR.tmp" "$ROOTFS_RX3_TAR"
  chmod 0644 "$ROOTFS_RX3_TAR"
fi
if [ -n "$XZ_CANDIDATE" ] && [ -f "$XZ_CANDIDATE/lib/libc.so.6" ] && [ -f "$XZ_CANDIDATE/root/pdj/rbp" ]; then
  log "Packaging /data/xz-run rootfs tarball -> $ROOTFS_XZ_TAR ..."
  tar --owner=0 --group=0 --numeric-owner -czf "$ROOTFS_XZ_TAR.tmp" -C "$XZ_CANDIDATE" .
  mv -f "$ROOTFS_XZ_TAR.tmp" "$ROOTFS_XZ_TAR"
  chmod 0644 "$ROOTFS_XZ_TAR"
fi

# Keep outputs accessible for non-root agents if built under sudo
if [ "$(id -u)" -eq 0 ]; then
  if [ -n "${SUDO_UID:-}" ] && [ -n "${SUDO_GID:-}" ]; then
    chown -R "$SUDO_UID:$SUDO_GID" "$OUT_DIR" "$ENGINEX_CACHE" 2>/dev/null || true
  fi
fi

log "Packaged EngineX Dual OS Switch bundle at: $OUT_DIR"
log "  - Runtime dir:   $RKB_OUT (copy/extract to /data/enginex/rkb on Prime 4)"
log "  - Root tarball:  $TAR_OUT"
if [ -f "$ROOTFS_XZ_TAR" ]; then
  log "  - XZ rootfs:     $ROOTFS_XZ_TAR (copy/extract to /data/xz-run on Prime 4)"
fi
if [ -f "$ROOTFS_RX3_TAR" ]; then
  log "  - RX3 rootfs:    $ROOTFS_RX3_TAR (copy/extract to /data/rbx3-run on Prime 4)"
fi
log "  - Installer:     $OUT_DIR/install-on-deck.sh"
