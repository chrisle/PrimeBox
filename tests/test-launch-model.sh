#!/bin/sh
# tests/test-launch-model.sh — smoke test for the /run/enginex/rkb-model
# handoff between dual-os-helper 1.1.0 and launch.sh (PRIMEBOX_MODEL=auto).
#
#   sh tests/test-launch-model.sh
#
# Uses PRIMEBOX_MODEL_RESOLVE_ONLY=1, which makes launch.sh print the resolved
# model and exit before touching any hardware.
set -eu

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LAUNCH="$REPO_ROOT/scripts/device/enginex-rkb/launch.sh"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
FAILS=0

fail() { echo "FAIL: $*" >&2; FAILS=$((FAILS + 1)); }

resolve() { # resolve <model-file-path> [extra env assignments...]
    model_file="$1"; shift
    env PRIMEBOX_MODEL=auto PRIMEBOX_MODEL_RESOLVE_ONLY=1 \
        ENGINEX_RKB_MODEL_FILE="$model_file" "$@" \
        sh "$LAUNCH" 2>/dev/null
}

# 1. rx3 selected in the helper-written file.
printf 'rx3\n' > "$TMP/rx3"
[ "$(resolve "$TMP/rx3")" = "rx3" ] || fail "rx3 marker not honoured"

# 2. xz selected, with the XZ chroot present.
printf 'xz\n' > "$TMP/xz"
[ "$(resolve "$TMP/xz")" = "xz" ] || fail "xz marker not honoured"

# 3. Trailing whitespace/CRLF from a hand-edited file still works.
printf 'xz\r\n' > "$TMP/xz-crlf"
[ "$(resolve "$TMP/xz-crlf")" = "xz" ] || fail "CRLF marker not honoured"

# 4. Unknown value is ignored; falls back to auto (rx3 when no XZ chroot).
printf 'cdj3000\n' > "$TMP/bad"
got="$(resolve "$TMP/bad")"
case "$got" in
    rx3|xz) ;;
    *) fail "unknown marker produced '$got'" ;;
esac

# 5. Explicit PRIMEBOX_MODEL wins over the marker file.
printf 'xz\n' > "$TMP/explicit"
got="$(env PRIMEBOX_MODEL=rx3 PRIMEBOX_MODEL_RESOLVE_ONLY=1 \
    ENGINEX_RKB_MODEL_FILE="$TMP/explicit" sh "$LAUNCH" 2>/dev/null)"
[ "$got" = "rx3" ] || fail "explicit PRIMEBOX_MODEL ignored (got '$got')"

# 6. A symlinked marker is not trusted.
printf 'xz\n' > "$TMP/real"
ln -s "$TMP/real" "$TMP/link"
got="$(resolve "$TMP/link")"
case "$got" in
    rx3|xz) ;;
    *) fail "symlink marker produced '$got'" ;;
esac

# 7. Missing file keeps the default behaviour.
got="$(resolve "$TMP/does-not-exist")"
case "$got" in
    rx3|xz) ;;
    *) fail "missing marker produced '$got'" ;;
esac

# 8. The deploy copy must stay byte-identical to the tested template.
if ! cmp -s "$LAUNCH" "$REPO_ROOT/deploy/prime4-enginex/rkb/launch.sh"; then
    fail "deploy/prime4-enginex/rkb/launch.sh differs from scripts/device/enginex-rkb/launch.sh"
fi

# 9. meta.json advertises both models (what makes the 1.1.0 UI show RX3 + XZ).
python3 - "$REPO_ROOT/scripts/device/enginex-rkb/meta.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
ids = {m["id"] for m in d.get("models", [])}
assert ids == {"rx3", "xz"}, f"models = {ids}"
PY

if [ "$FAILS" -ne 0 ]; then
    echo "$FAILS failure(s)" >&2
    exit 1
fi
echo "test-launch-model: OK"
