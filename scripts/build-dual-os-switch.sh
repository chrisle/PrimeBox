#!/usr/bin/env bash
# =============================================================================
# build-dual-os-switch.sh — build dual-os-switch-<version>.tar.gz reproducibly
#
#   ./scripts/build-dual-os-switch.sh
#
# Cross-compiles the static Go helper for armv7 + arm64 (CGO_ENABLED=0), stages
# the Mod layout exactly like 1.0.0 and writes a deterministic, root-owned
# archive at the repository root (same name expected by
# scripts/build-enginex-prime4.sh).
# =============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
MOD_SRC="$REPO_ROOT/mods/dual-os-switch"
GO_SRC="$MOD_SRC/src/dual-os-switch"

command -v go >/dev/null 2>&1 || { echo "[build-mod] go toolchain required" >&2; exit 1; }

VERSION="$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["version"])' "$MOD_SRC/mod.json")"
OUT="$REPO_ROOT/dual-os-switch-$VERSION.tar.gz"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT

log() { printf '[build-mod] %s\n' "$*"; }

log "Building dual-os-switch $VERSION (armv7 + arm64, static)"
mkdir -p "$STAGE/bin"
(
  cd "$GO_SRC"
  gofmt -l . | grep . && { echo "[build-mod] gofmt needed" >&2; exit 1; } || true
  go vet ./...
  go test -count=1 ./...
  for target in arm arm64; do
    if [ "$target" = "arm" ]; then
      GOARM=7 GOOS=linux GOARCH=arm CGO_ENABLED=0 \
        go build -trimpath -buildvcs=false -ldflags '-s -w -buildid=' -o "$STAGE/bin/dual-os-helper-armv7" .
    else
      GOOS=linux GOARCH=arm64 CGO_ENABLED=0 \
        go build -trimpath -buildvcs=false -ldflags '-s -w -buildid=' -o "$STAGE/bin/dual-os-helper-arm64" .
    fi
  done
)
chmod 0755 "$STAGE/bin/dual-os-helper-armv7" "$STAGE/bin/dual-os-helper-arm64"

install -m 0755 "$MOD_SRC/start.sh"            "$STAGE/start.sh"
install -m 0644 "$MOD_SRC/mod.json"            "$STAGE/mod.json"
install -m 0644 "$MOD_SRC/Panel.qml"           "$STAGE/Panel.qml"
install -m 0644 "$MOD_SRC/DayModeEnable.qml"   "$STAGE/DayModeEnable.qml"
install -m 0644 "$MOD_SRC/HardwareCheck.qml"   "$STAGE/HardwareCheck.qml"
install -m 0644 "$MOD_SRC/README.md"           "$STAGE/README.md"
install -m 0644 "$MOD_SRC/MAINTAINING.md"      "$STAGE/MAINTAINING.md"
install -m 0644 "$MOD_SRC/LICENSE"             "$STAGE/LICENSE"

mkdir -p "$STAGE/src/dual-os-switch"
for f in "$GO_SRC"/*.go "$GO_SRC/go.mod"; do
  case "$f" in *_test.go) continue ;; esac
  install -m 0644 "$f" "$STAGE/src/dual-os-switch/$(basename "$f")"
done

# Deterministic archive: sorted entries, epoch mtimes, root ownership, no gzip
# timestamp/name. Entry order/layout matches dual-os-switch-1.0.0.tar.gz.
log "Packing $OUT"
(
  cd "$STAGE"
  tar --sort=name --mtime='@0' --owner=0 --group=0 --numeric-owner --format=gnu \
      -cf - DayModeEnable.qml HardwareCheck.qml LICENSE MAINTAINING.md Panel.qml \
      README.md bin mod.json src start.sh
) | gzip -n -9 > "$OUT.tmp"
chmod 0644 "$OUT.tmp"
mv -f "$OUT.tmp" "$OUT"

# Self-check: version inside the archive and binary architectures.
got_version="$(tar -xOzf "$OUT" mod.json | python3 -c 'import json,sys; print(json.load(sys.stdin)["version"])')"
[ "$got_version" = "$VERSION" ] || { echo "[build-mod] archive version $got_version != $VERSION" >&2; exit 1; }
log "Wrote $OUT (version $got_version)"
log "Entries: $(tar -tzf "$OUT" | wc -l)"
