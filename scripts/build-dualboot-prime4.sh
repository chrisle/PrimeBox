#!/usr/bin/env bash
# =============================================================================
# build-dualboot-prime4.sh — Single-command Ubuntu builder for DualBoot Engine Prime4 (Prime 4 / GO)
#
# Typical workflow:
#   1) One-time root setup (installs ONLY missing Ubuntu packages + caches offline
#      Rust crates & DirectFB source so isolated non-root agents can build offline):
#        sudo ./scripts/build-dualboot-prime4.sh --install-deps
#
#   2) Isolated / non-root / single-command build (auto-checks deps & builds):
#        ./scripts/build-dualboot-prime4.sh --target=prime4
#
#   Or run once as root without flags to install missing deps AND build at once:
#        sudo ./scripts/build-dualboot-prime4.sh
#
# Options:
#   --install-deps       Check dependencies and install missing ones (needs root),
#                        plus vendor Cargo crates & cache DirectFB 1.4.16 source
#   --check              Only check dependencies and exit 0 (ok) or 1 (missing)
#   --no-install         Do not run apt-get even if root
#   --target=NAME        prime4 (JC11, default), primego (JP11), or all
#   --rx3=PATH           Path to extracted XDJ-RX3 rootfs (auto-detected)
#   --xz=PATH            Path to extracted XDJ-XZ rootfs (auto-detected)
#   --upd=PATH           Path to XDJ-RX3 .UPD firmware file (optional)
#   --upd-xz=PATH        Path to XDJ-XZ .UPD firmware file (optional)
#   --key=PATH           Path to keys/aes256.key (default: keys/aes256.key)
#   --key-xz=PATH        Path to keys/xz-aes256.key (default: keys/xz-aes256.key)
#   --directfb-src=PATH  Path to DirectFB 1.4.16 source tree (optional)
#   --skip-directfb      Skip building libdirectfb_fbdev.so
#   -h, --help           Show this help
# =============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
CACHE_DIR="$REPO_ROOT/.cache"

TARGET="prime4"
MODE="auto"          # auto | install-deps | check
NO_INSTALL=0
SKIP_DIRECTFB=0
RX3_ROOTFS="${RX3_ROOTFS:-}"
XZ_ROOTFS="${XZ_ROOTFS:-}"
UPD_PATH="${UPD_PATH:-}"
UPD_XZ_PATH="${UPD_XZ_PATH:-}"
KEY_PATH="${KEY_PATH:-$REPO_ROOT/keys/aes256.key}"
KEY_XZ_PATH="${KEY_XZ_PATH:-$REPO_ROOT/keys/xz-aes256.key}"
DIRECTFB_SRC="${DIRECTFB_SRC:-}"

for arg in "$@"; do
  case "$arg" in
    --install-deps)      MODE="install-deps" ;;
    --check)             MODE="check" ;;
    --no-install)        NO_INSTALL=1 ;;
    --skip-directfb)     SKIP_DIRECTFB=1 ;;
    --target=*)          TARGET="${arg#*=}" ;;
    --rx3=*)             RX3_ROOTFS="${arg#*=}" ;;
    --xz=*)              XZ_ROOTFS="${arg#*=}" ;;
    --upd=*)             UPD_PATH="${arg#*=}" ;;
    --upd-xz=*)          UPD_XZ_PATH="${arg#*=}" ;;
    --key=*)             KEY_PATH="${arg#*=}" ;;
    --key-xz=*)          KEY_XZ_PATH="${arg#*=}" ;;
    --directfb-src=*)    DIRECTFB_SRC="${arg#*=}" ;;
    -h|--help)
      sed -n '2,31p' "$0" | sed 's/^# \?//'
      exit 0
      ;;
    *)
      echo "Unknown option: $arg" >&2
      exit 2
      ;;
  esac
done

case "$TARGET" in
  prime4|JC11|jc11)    TARGET="prime4" ;;
  primego|JP11|jp11)   TARGET="primego" ;;
  all)                 TARGET="all" ;;
  *)
    echo "Invalid --target='$TARGET'. Expected prime4, primego, or all." >&2
    exit 2
    ;;
esac

log()  { printf '[dualboot] %s\n' "$*"; }
warn() { printf '[dualboot][WARN] %s\n' "$*" >&2; }
err()  { printf '[dualboot][ERROR] %s\n' "$*" >&2; }

# Ensure common user toolchains (e.g. ~/.cargo/bin) are visible
export PATH="$HOME/.cargo/bin:/usr/local/cargo/bin:$PATH"

# -----------------------------------------------------------------------------
# 1. Dependency checking (respects already-installed binaries/packages)
# -----------------------------------------------------------------------------
has_dpkg() {
  command -v dpkg-query >/dev/null 2>&1 &&
    dpkg-query -W -f='${Status}' "$1" 2>/dev/null | grep -q '^install ok installed$'
}

MISSING_PKGS=()

check_cmd_or_pkg() {
  local cmd="$1"
  local pkg="$2"
  local label="${3:-$1}"
  if command -v "$cmd" >/dev/null 2>&1; then
    printf '  [OK]      %-28s (%s)\n' "$label" "$(command -v "$cmd")"
  else
    printf '  [MISSING] %-28s -> apt package: %s\n' "$label" "$pkg"
    MISSING_PKGS+=("$pkg")
  fi
}

check_pkg_only() {
  local pkg="$1"
  local check_file="${2:-}"
  if { [ -n "$check_file" ] && [ -e "$check_file" ]; } || has_dpkg "$pkg"; then
    printf '  [OK]      %-28s (package %s)\n' "$pkg" "$pkg"
  else
    printf '  [MISSING] %-28s -> apt package: %s\n' "$pkg" "$pkg"
    MISSING_PKGS+=("$pkg")
  fi
}

check_dependencies() {
  MISSING_PKGS=()
  log "Checking Ubuntu build dependencies..."

  check_cmd_or_pkg arm-linux-gnueabi-gcc     gcc-arm-linux-gnueabi     "ARM soft-float C compiler"
  check_cmd_or_pkg arm-linux-gnueabi-objdump binutils-arm-linux-gnueabi "ARM binutils"
  check_pkg_only   libc6-dev-armel-cross     "/usr/arm-linux-gnueabi/include/stdio.h"
  check_cmd_or_pkg gcc                       gcc                       "Host C compiler"
  check_cmd_or_pkg g++                       g++                       "Host C++ compiler (fluxcomp)"
  check_cmd_or_pkg make                      make                      "GNU Make"
  check_cmd_or_pkg cargo                     cargo                     "Rust Cargo"
  check_cmd_or_pkg rustc                     rustc                     "Rust compiler"
  check_cmd_or_pkg python3                   python3                   "Python 3"
  check_cmd_or_pkg patchelf                  patchelf                  "patchelf"
  check_cmd_or_pkg patch                     patch                     "patch (DirectFB)"
  check_cmd_or_pkg 7z                        p7zip-full                "7-Zip (ISO extraction)"
  check_cmd_or_pkg unzip                     unzip                     "unzip"
  check_cmd_or_pkg bzip2                     bzip2                     "bzip2"
  check_cmd_or_pkg openssl                   openssl                   "openssl"
  check_cmd_or_pkg autoconf                  autoconf                  "autoconf (DirectFB)"
  check_cmd_or_pkg automake                  automake                  "automake (DirectFB)"
  check_cmd_or_pkg libtoolize                libtool                   "libtool (DirectFB)"
  check_cmd_or_pkg pkg-config                pkg-config                "pkg-config"
  check_cmd_or_pkg git                       git                       "git"
  check_cmd_or_pkg curl                      curl                      "curl"
  check_cmd_or_pkg file                      file                      "file"
  check_pkg_only   linux-libc-dev            "/usr/include/sound/asequencer.h"

  # Deduplicate MISSING_PKGS cleanly
  if [ "${#MISSING_PKGS[@]}" -gt 0 ]; then
    mapfile -t MISSING_PKGS < <(printf '%s\n' "${MISSING_PKGS[@]}" | awk '!seen[$0]++')
  fi
}

install_missing_dependencies() {
  if [ "${#MISSING_PKGS[@]}" -eq 0 ]; then
    log "All required dependencies are already installed."
    return 0
  fi

  if [ "$(id -u)" -ne 0 ]; then
    err "Missing packages: ${MISSING_PKGS[*]}"
    err "Run once as root to install missing dependencies:"
    err "  sudo $0 --install-deps"
    return 1
  fi

  if ! command -v apt-get >/dev/null 2>&1; then
    err "apt-get not found; please install manually: ${MISSING_PKGS[*]}"
    return 1
  fi

  log "Installing missing packages: ${MISSING_PKGS[*]}"
  DEBIAN_FRONTEND=noninteractive apt-get update
  DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "${MISSING_PKGS[@]}"
}

prepare_offline_cache() {
  mkdir -p "$CACHE_DIR"

  # 1) Pre-vendor Cargo crates for rx3dec so isolated/offline non-root builds work
  if command -v cargo >/dev/null 2>&1 && [ ! -d "$CACHE_DIR/vendor" ]; then
    log "Caching Rust crates for tools/rx3dec into .cache/vendor ..."
    if (cd "$REPO_ROOT/tools/rx3dec" && cargo vendor "$CACHE_DIR/vendor" > "$CACHE_DIR/cargo-vendor.toml" 2>/dev/null); then
      chmod -R a+rX "$CACHE_DIR/vendor" "$CACHE_DIR/cargo-vendor.toml" 2>/dev/null || true
      log "Rust crates vendored cleanly into .cache/vendor."
    else
      warn "Could not vendor Rust crates (no internet or crates not cached); non-offline cargo will still work if online."
      rm -rf "$CACHE_DIR/vendor" "$CACHE_DIR/cargo-vendor.toml"
    fi
  fi

  # 2) Cache DirectFB 1.4 source tree into .cache/directfb-1.4.16 for offline DirectFB builds
  if [ "$SKIP_DIRECTFB" -eq 0 ] && [ ! -d "$CACHE_DIR/directfb-1.4.16" ]; then
    if command -v git >/dev/null 2>&1; then
      log "Cloning DirectFB branch directfb-1.4 into .cache/directfb-1.4.16 ..."
      if git clone --depth 1 --branch directfb-1.4 https://github.com/deniskropp/DirectFB.git "$CACHE_DIR/directfb-1.4.16" 2>/dev/null; then
        chmod -R a+rX "$CACHE_DIR/directfb-1.4.16" 2>/dev/null || true
        log "DirectFB 1.4 cached cleanly."
      else
        warn "Could not clone DirectFB branch directfb-1.4 (offline?); skipping cache."
        rm -rf "$CACHE_DIR/directfb-1.4.16"
      fi
    fi
  fi

  # 3) Cache & build host fluxcomp (needed by DirectFB git checkout src/core/*.flux)
  if [ "$SKIP_DIRECTFB" -eq 0 ]; then
    ensure_fluxcomp || true
  fi
}

ensure_fluxcomp() {
  local bin_dir="$CACHE_DIR/bin"
  local flux_bin="$bin_dir/fluxcomp"
  export PATH="$bin_dir:$PATH"
  if command -v fluxcomp >/dev/null 2>&1; then
    return 0
  fi
  command -v g++ >/dev/null 2>&1 || { warn "g++ missing; cannot build fluxcomp"; return 1; }
  local flux_src="$CACHE_DIR/flux"
  if [ ! -f "$flux_src/src/fluxcomp.cpp" ]; then
    command -v git >/dev/null 2>&1 || return 1
    log "Cloning DirectFB flux compiler into .cache/flux ..."
    rm -rf "$flux_src"
    git clone --depth 1 https://github.com/deniskropp/flux.git "$flux_src" 2>/dev/null || {
      rm -rf "$flux_src"
      return 1
    }
  fi
  mkdir -p "$bin_dir" "$CACHE_DIR/flux-inc"
  cat > "$CACHE_DIR/flux-inc/config.h" <<'FEOF'
#define PACKAGE "flux"
#define VERSION "1.4.4"
#define FLUXCOMP_MAJOR_VERSION 1
#define FLUXCOMP_MINOR_VERSION 4
#define FLUXCOMP_MICRO_VERSION 4
#define FLUXCOMP_VERSION "1.4.4"
FEOF
  log "Building host fluxcomp -> $flux_bin ..."
  g++ -O2 -I"$CACHE_DIR/flux-inc" "$flux_src/src/fluxcomp.cpp" -o "$flux_bin"
  chmod 0755 "$flux_bin"
}

check_dependencies

if [ "$MODE" = "check" ]; then
  if [ "${#MISSING_PKGS[@]}" -eq 0 ]; then
    log "Dependency check PASSED."
    exit 0
  else
    err "Dependency check FAILED. Missing: ${MISSING_PKGS[*]}"
    exit 1
  fi
fi

if [ "$MODE" = "install-deps" ]; then
  install_missing_dependencies
  prepare_offline_cache
  log "Root dependency setup & offline cache preparation complete."
  log "Now any isolated/non-root agent can build with: ./scripts/build-dualboot-prime4.sh --target=$TARGET"
  exit 0
fi

# MODE == auto
if [ "${#MISSING_PKGS[@]}" -gt 0 ]; then
  if [ "$(id -u)" -eq 0 ] && [ "$NO_INSTALL" -eq 0 ]; then
    install_missing_dependencies
    prepare_offline_cache
  else
    err "Cannot build: missing packages (${MISSING_PKGS[*]})."
    err "Run once as root first: sudo $0 --install-deps"
    exit 1
  fi
elif [ "$(id -u)" -eq 0 ] && [ "$NO_INSTALL" -eq 0 ]; then
  prepare_offline_cache
fi

# -----------------------------------------------------------------------------
# 2. Build tools/rx3dec (Rust, works offline if .cache/vendor exists)
# -----------------------------------------------------------------------------
log "Building tools/rx3dec..."
RX3DEC_BIN="$REPO_ROOT/tools/rx3dec/target/release/rx3dec"
if [ -d "$CACHE_DIR/vendor" ] && [ -s "$CACHE_DIR/cargo-vendor.toml" ]; then
  CARGO_TEMP_CFG="$REPO_ROOT/tools/rx3dec/.cargo-offline.toml"
  cp "$CACHE_DIR/cargo-vendor.toml" "$CARGO_TEMP_CFG"
  trap 'rm -f "$REPO_ROOT/tools/rx3dec/.cargo-offline.toml"' EXIT
  (cd "$REPO_ROOT/tools/rx3dec" && cargo build --release --offline --config "$CARGO_TEMP_CFG")
  rm -f "$CARGO_TEMP_CFG"
else
  (cd "$REPO_ROOT/tools/rx3dec" && cargo build --release)
fi
[ -x "$RX3DEC_BIN" ] || { err "rx3dec binary not produced"; exit 1; }
log "Built $RX3DEC_BIN"

# -----------------------------------------------------------------------------
# 3. Locate or extract XDJ-RX3 & XDJ-XZ rootfs + patched rbp-audio-{rx3,xz}
# -----------------------------------------------------------------------------
detect_rx3_rootfs() {
  if [ -n "$RX3_ROOTFS" ] && [ -f "$RX3_ROOTFS/lib/libc.so.6" ]; then
    echo "$RX3_ROOTFS"
    return 0
  fi
  for cand in \
    "$REPO_ROOT/extracted/XDJRX3-rootfs" \
    "$REPO_ROOT/extracted/XDJRX3" \
    "$REPO_ROOT/extracted/rootfs"; do
    if [ -f "$cand/lib/libc.so.6" ]; then
      echo "$cand"
      return 0
    fi
  done
  return 1
}

detect_xz_rootfs() {
  if [ -n "$XZ_ROOTFS" ] && [ -f "$XZ_ROOTFS/lib/libc.so.6" ]; then
    echo "$XZ_ROOTFS"
    return 0
  fi
  for cand in \
    "$REPO_ROOT/extracted/XDJXZ-rootfs" \
    "$REPO_ROOT/extracted/XDJXZ"; do
    if [ -f "$cand/lib/libc.so.6" ]; then
      echo "$cand"
      return 0
    fi
  done
  return 1
}

extract_firmware_rootfs() {
  local label="$1"
  local upd_file="$2"
  local key_file="$3"
  local iso_path="$4"
  local iso_dir="$5"
  local rootfs_out="$6"

  log "Decrypting and extracting $label firmware from $upd_file..."
  mkdir -p "$iso_dir" "$rootfs_out"
  if [ ! -s "$iso_path" ]; then
    "$RX3DEC_BIN" "$upd_file" "$key_file" "$iso_path"
  fi
  if [ ! -f "$iso_dir/images/rootfs.cramfs" ]; then
    7z x -y "$iso_path" -o"$iso_dir" >/dev/null
  fi
  if [ ! -f "$rootfs_out/lib/libc.so.6" ]; then
    python3 "$REPO_ROOT/tools/uncramfs.py" "$iso_dir/images/rootfs.cramfs" "$rootfs_out"
  fi
  if [ ! -d "$rootfs_out/root/gui/pset" ] && [ -f "$iso_dir/images/gui.tar.gz" ]; then
    mkdir -p "$rootfs_out/root/gui"
    tar -xzf "$iso_dir/images/gui.tar.gz" -C "$rootfs_out/root/gui"
  fi
  if [ ! -f "$rootfs_out/root/pdj/rbp" ] && [ -f "$iso_dir/images/pdj.tar.gz" ]; then
    mkdir -p "$rootfs_out/root/pdj"
    tar -xzf "$iso_dir/images/pdj.tar.gz" -C "$rootfs_out/root"
  fi
  if [ -f "$iso_dir/images/settings.tar.gz" ] && [ ! -d "$rootfs_out/root/settings" ]; then
    local first_ent
    first_ent="$(tar -tzf "$iso_dir/images/settings.tar.gz" 2>/dev/null | head -n 1 || true)"
    case "$first_ent" in
      settings/*|./settings/*)
        tar -xzf "$iso_dir/images/settings.tar.gz" -C "$rootfs_out/root"
        ;;
      *)
        mkdir -p "$rootfs_out/root/settings"
        tar -xzf "$iso_dir/images/settings.tar.gz" -C "$rootfs_out/root/settings"
        ;;
    esac
  fi
}

if ! RX3_ROOTFS="$(detect_rx3_rootfs)"; then
  if [ -z "$UPD_PATH" ]; then
    UPD_PATH="$(find "$REPO_ROOT/extracted" -maxdepth 3 -type f \( -iname 'XDJRX3.UPD' -o -iname 'XDJ-RX3.UPD' \) 2>/dev/null | head -n 1 || true)"
  fi
  if [ -n "$UPD_PATH" ] && [ -f "$UPD_PATH" ] && [ -f "$KEY_PATH" ]; then
    extract_firmware_rootfs "XDJ-RX3" "$UPD_PATH" "$KEY_PATH" \
      "$REPO_ROOT/extracted/XDJRX3.iso" "$REPO_ROOT/extracted/XDJRX3" "$REPO_ROOT/extracted/XDJRX3-rootfs"
    RX3_ROOTFS="$(detect_rx3_rootfs || true)"
  fi
fi

if ! XZ_ROOTFS="$(detect_xz_rootfs)"; then
  if [ -z "$UPD_XZ_PATH" ]; then
    UPD_XZ_PATH="$(find "$REPO_ROOT/extracted" -maxdepth 3 -type f \( -iname 'XDJXZ.UPD' -o -iname 'XDJ-XZ.UPD' \) 2>/dev/null | head -n 1 || true)"
  fi
  if [ -n "$UPD_XZ_PATH" ] && [ -f "$UPD_XZ_PATH" ] && [ -f "$KEY_XZ_PATH" ]; then
    extract_firmware_rootfs "XDJ-XZ" "$UPD_XZ_PATH" "$KEY_XZ_PATH" \
      "$REPO_ROOT/extracted/XDJXZ.iso" "$REPO_ROOT/extracted/XDJXZ" "$REPO_ROOT/extracted/XDJXZ-rootfs"
    XZ_ROOTFS="$(detect_xz_rootfs || true)"
  fi
fi

RBP_RX3_PATCHED="$REPO_ROOT/extracted/rbp-audio-rx3"
RBP_XZ_PATCHED="$REPO_ROOT/extracted/rbp-audio-xz"
RBP_PATCHED="$REPO_ROOT/extracted/rbp-audio"

if [ -n "$RX3_ROOTFS" ]; then
  STOCK_RBP=""
  for cand in "$RX3_ROOTFS/root/pdj/rbp" "$RX3_ROOTFS/pdj/rbp" "$REPO_ROOT/extracted/XDJRX3/pdj/rbp"; do
    if [ -f "$cand" ]; then
      STOCK_RBP="$cand"
      break
    fi
  done
  if [ -n "$STOCK_RBP" ]; then
    log "Patching XDJ-RX3 rbp ($STOCK_RBP -> $RBP_RX3_PATCHED)..."
    mkdir -p "$(dirname "$RBP_RX3_PATCHED")"
    python3 "$REPO_ROOT/tools/patch-rbp/rbp_patch.py" --target=rx3 "$STOCK_RBP" -o "$RBP_RX3_PATCHED"
    cp -f "$RBP_RX3_PATCHED" "$RBP_PATCHED"
  fi
fi

if [ -n "$XZ_ROOTFS" ]; then
  STOCK_XZ_RBP=""
  for cand in "$XZ_ROOTFS/root/pdj/rbp" "$XZ_ROOTFS/pdj/rbp" "$REPO_ROOT/extracted/XDJXZ/pdj/rbp"; do
    if [ -f "$cand" ]; then
      STOCK_XZ_RBP="$cand"
      break
    fi
  done
  if [ -n "$STOCK_XZ_RBP" ]; then
    log "Patching XDJ-XZ rbp ($STOCK_XZ_RBP -> $RBP_XZ_PATCHED)..."
    mkdir -p "$(dirname "$RBP_XZ_PATCHED")"
    python3 "$REPO_ROOT/tools/patch-rbp/rbp_patch.py" --target=xz "$STOCK_XZ_RBP" -o "$RBP_XZ_PATCHED"
    [ -f "$RBP_PATCHED" ] || cp -f "$RBP_XZ_PATCHED" "$RBP_PATCHED"
  fi
fi

# Pick sysroot for soft-float glibc-2.13 shims + DirectFB build
SHIM_SYSROOT=""
if [ -n "$RX3_ROOTFS" ] && [ -f "$RX3_ROOTFS/lib/libdl.so.2" ]; then
  SHIM_SYSROOT="$RX3_ROOTFS"
elif [ -n "$XZ_ROOTFS" ] && [ -f "$XZ_ROOTFS/lib/libdl.so.2" ]; then
  SHIM_SYSROOT="$XZ_ROOTFS"
fi

# -----------------------------------------------------------------------------
# 4. Compile ARM32 soft-float static tools & shims
# -----------------------------------------------------------------------------
log "Building static ARM32 test/debug helpers (seqinject2, udplog)..."
make -C "$REPO_ROOT/scripts/shims" seqinject2 udplog

SHIMS_BUILT=0
if [ -n "$SHIM_SYSROOT" ]; then
  log "Building ARM32 soft-float LD_PRELOAD shims against sysroot: $SHIM_SYSROOT"
  make -C "$REPO_ROOT/scripts/shims" clean
  make -C "$REPO_ROOT/scripts/shims" all check RX3="$SHIM_SYSROOT"

  # Fail if any GLIBC > 2.7 sneaks in
  for f in knobshim2.so audioshim.so fbshim-tsc.so gpioshim.so tscshim.so crashcatch.so; do
    BAD_VER=$(arm-linux-gnueabi-objdump -T "$REPO_ROOT/scripts/shims/$f" 2>/dev/null \
      | grep -oE 'GLIBC_[0-9]+\.[0-9]+' \
      | awk -F_ '$2+0 > 2.7 {print}' || true)
    if [ -n "$BAD_VER" ]; then
      err "$f references unsupported GLIBC > 2.7 symbols: $BAD_VER"
      exit 1
    fi
    if arm-linux-gnueabi-readelf -A "$REPO_ROOT/scripts/shims/$f" 2>/dev/null | grep -qi 'Tag_ABI_VFP_args'; then
      err "$f is hard-float (must be soft-float EABI5)"
      exit 1
    fi
  done
  SHIMS_BUILT=1
else
  warn "Neither RX3 nor XZ rootfs found (set --rx3=PATH / --xz=PATH)."
  warn "Running ARM32 soft-float object compilation check on all C shims (no proprietary sysroot needed)..."
  OBJ_DIR="$CACHE_DIR/shim-objs"
  mkdir -p "$OBJ_DIR"
  for src in "$REPO_ROOT"/scripts/shims/*.c; do
    base="$(basename "$src" .c)"
    arm-linux-gnueabi-gcc -O2 -march=armv5t -mfloat-abi=soft -fno-stack-protector \
      -fPIC -Wall -Wextra -Wno-unused-parameter -c "$src" -o "$OBJ_DIR/$base.o"
    if arm-linux-gnueabi-readelf -A "$OBJ_DIR/$base.o" 2>/dev/null | grep -qi 'Tag_ABI_VFP_args'; then
      err "$base.o is hard-float!"
      exit 1
    fi
  done
  log "All C shims compiled cleanly to ARMv5T soft-float object files in $OBJ_DIR."
fi

# -----------------------------------------------------------------------------
# 5. Build patched DirectFB fbdev module (if DirectFB src + sysroot present)
# -----------------------------------------------------------------------------
DFB_SO_OUT="$CACHE_DIR/libdirectfb_fbdev-rot16.so"
if [ "$SKIP_DIRECTFB" -eq 0 ] && [ -n "$SHIM_SYSROOT" ]; then
  if [ -z "$DIRECTFB_SRC" ] && [ ! -f "$CACHE_DIR/directfb-1.4.16/autogen.sh" ] && command -v git >/dev/null 2>&1; then
    log "Cloning DirectFB branch directfb-1.4 into .cache/directfb-1.4.16 ..."
    rm -rf "$CACHE_DIR/directfb-1.4.16"
    git clone --depth 1 --branch directfb-1.4 https://github.com/deniskropp/DirectFB.git "$CACHE_DIR/directfb-1.4.16" || true
  fi
  if [ -z "$DIRECTFB_SRC" ] && [ -f "$CACHE_DIR/directfb-1.4.16/autogen.sh" ]; then
    DIRECTFB_SRC="$CACHE_DIR/directfb-1.4.16"
  fi
  if [ -n "$DIRECTFB_SRC" ] && [ -d "$DIRECTFB_SRC" ]; then
    ensure_fluxcomp
    log "Building patched DirectFB 1.4.16 fbdev module from $DIRECTFB_SRC..."
    DFB_WORK="$CACHE_DIR/directfb-build"
    rm -rf "$DFB_WORK"
    cp -a "$DIRECTFB_SRC" "$DFB_WORK"
    (
      cd "$DFB_WORK"
      patch -p1 < "$REPO_ROOT/tools/build-directfb/directfb-full.diff"

      # Provide glibc 2.13 compat_shim.c expected by systems/fbdev/Makefile.am
      if [ ! -f systems/fbdev/compat_shim.c ]; then
        cat > systems/fbdev/compat_shim.c <<'CEOF'
#define _GNU_SOURCE
#define fstat __glibc_redirect_fstat
#include <sys/stat.h>
#undef fstat
#include <sys/syscall.h>
#include <unistd.h>

int __fxstat(int ver, int fd, struct stat *buf)
{
    (void)ver;
    return (int)syscall(SYS_fstat, fd, buf);
}

int fstat(int fd, struct stat *buf)
{
    return (int)syscall(SYS_fstat, fd, buf);
}

unsigned long __fdelt_chk(unsigned long d)
{
    return d / (8 * sizeof(unsigned long));
}
CEOF
      fi

      export PATH="$CACHE_DIR/bin:$PATH"
      export CC=arm-linux-gnueabi-gcc
      export CFLAGS="-O2 -march=armv5t -mfloat-abi=soft -fno-stack-protector -U_TIME_BITS -U_FILE_OFFSET_BITS -Wno-int-conversion -Wno-incompatible-pointer-types -Wno-implicit-function-declaration -Wno-implicit-int --sysroot=$SHIM_SYSROOT"
      export LDFLAGS="--sysroot=$SHIM_SYSROOT -Wl,-rpath-link,$SHIM_SYSROOT/lib:$SHIM_SYSROOT/usr/lib"
      ./autogen.sh \
        --host=arm-linux-gnueabi \
        --prefix=/usr \
        --disable-x11 --disable-sdl --disable-vnc --disable-avifile \
        --disable-video4linux --disable-video4linux2 \
        --disable-freetype --disable-png --disable-jpeg --disable-gif \
        --disable-armasm \
        --with-gfxdrivers=none --with-inputdrivers=none \
        --disable-osx --disable-devmem >/dev/null
      make -j"$(nproc)" -C include >/dev/null
      make -j"$(nproc)" -C lib/direct >/dev/null
      make -j"$(nproc)" -C lib/fusion >/dev/null
      make -j"$(nproc)" -C src >/dev/null
      make -j"$(nproc)" -C systems/fbdev libdirectfb_fbdev.la
      if [ -e "$SHIM_SYSROOT/usr/lib/libdirectfb-1.4.so.0" ]; then
        for s in libdirect-1.4.so.6 libfusion-1.4.so.6 libdirectfb-1.4.so.6; do
          patchelf --replace-needed "$s" "${s%.6}.0" systems/fbdev/.libs/libdirectfb_fbdev.so 2>/dev/null || true
        done
      fi
      cp systems/fbdev/.libs/libdirectfb_fbdev.so "$DFB_SO_OUT"
    )
    BAD_DFB_GLIBC=$(arm-linux-gnueabi-objdump -T "$DFB_SO_OUT" 2>/dev/null \
      | grep -oE 'GLIBC_[0-9]+\.[0-9]+' \
      | awk -F_ '$2+0 > 2.7 {print}' || true)
    if [ -n "$BAD_DFB_GLIBC" ]; then
      err "$DFB_SO_OUT references unsupported GLIBC > 2.7 symbols: $BAD_DFB_GLIBC"
      exit 1
    fi
    log "Built DirectFB module: $DFB_SO_OUT (GLIBC <= 2.7 verified)"
  else
    warn "DirectFB source not cached; skipping libdirectfb_fbdev.so build (run --install-deps or pass --directfb-src=PATH)."
  fi
fi

# -----------------------------------------------------------------------------
# 6. Package deploy bundle(s)
# -----------------------------------------------------------------------------
package_target() {
  local tgt="$1"
  local dev_code="JP11"
  local watch_mode="rear"
  if [ "$tgt" = "prime4" ]; then
    dev_code="JC11"
    watch_mode="all"
  fi

  local out="$REPO_ROOT/deploy/$tgt"
  mkdir -p "$out"

  cp "$REPO_ROOT/scripts/device/fix-dev.sh" \
     "$REPO_ROOT/scripts/device/usb-watch.sh" \
     "$REPO_ROOT/scripts/device/start-rb.sh" \
     "$REPO_ROOT/scripts/device/restart-knob2.sh" \
     "$REPO_ROOT/scripts/device/launcher.conf" \
     "$out/"
  chmod +x "$out/"*.sh

  cp "$REPO_ROOT/scripts/shims/seqinject2" "$REPO_ROOT/scripts/shims/udplog" "$out/"

  if [ "$SHIMS_BUILT" -eq 1 ]; then
    cp "$REPO_ROOT/scripts/shims/knobshim2.so" \
       "$REPO_ROOT/scripts/shims/audioshim.so" \
       "$REPO_ROOT/scripts/shims/fbshim-tsc.so" \
       "$REPO_ROOT/scripts/shims/crashcatch.so" \
       "$out/"
  fi

  if [ -f "$RBP_PATCHED" ]; then
    cp "$RBP_PATCHED" "$out/rbp-audio"
    chmod 755 "$out/rbp-audio"
  fi
  if [ -f "$RBP_RX3_PATCHED" ]; then
    cp "$RBP_RX3_PATCHED" "$out/rbp-audio-rx3"
    chmod 755 "$out/rbp-audio-rx3"
  fi
  if [ -f "$RBP_XZ_PATCHED" ]; then
    cp "$RBP_XZ_PATCHED" "$out/rbp-audio-xz"
    chmod 755 "$out/rbp-audio-xz"
  fi

  if [ -f "$DFB_SO_OUT" ]; then
    cp "$DFB_SO_OUT" "$out/libdirectfb_fbdev-rot16.so"
    chmod 755 "$out/libdirectfb_fbdev-rot16.so"
  fi

  cat > "$out/dualboot-target.env" <<EOF
# Target preset generated by build-dualboot-prime4.sh
DUALBOOT_MODEL=auto
DUALBOOT_DEVICE=$dev_code
DUALBOOT_AUTOIP=auto
USBWATCH_MODE=$watch_mode
DFB_CONVERT_32=1
DFB_SCALE_MODE=fit
AUDIOSHIM_MIX_DECKS=auto
EOF

  log "Packaged deploy/$tgt ($dev_code)"
}

if [ "$TARGET" = "all" ]; then
  package_target prime4
  package_target primego
else
  package_target "$TARGET"
fi

# Preserve non-root / isolated agent writability if invoked via sudo/root
if [ "$(id -u)" -eq 0 ]; then
  for d in "$CACHE_DIR" "$REPO_ROOT/deploy" "$REPO_ROOT/tools/rx3dec/target"; do
    [ -e "$d" ] || continue
    if [ -n "${SUDO_UID:-}" ] && [ -n "${SUDO_GID:-}" ]; then
      chown -R "$SUDO_UID:$SUDO_GID" "$d" 2>/dev/null || true
    fi
    chmod -R a+rwX "$d" 2>/dev/null || true
  done
fi

log "Build complete."
