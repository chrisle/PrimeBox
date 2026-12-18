#!/bin/sh
# get-firmware.sh - full automated DualBoot Engine Prime4 setup for XDJ-XZ (v1.26) & XDJ-RX3 (v1.20):
#   1) select target (--target=xz|rx3|all, or interactive menu)
#   2) download official Pioneer/AlphaTheta firmware (.UPD)
#   3) download official GPL archives and extract/verify keys/xz-aes256.key & keys/aes256.key
#   4) decrypt ISO, unpack cramfs/gui/pdj without loop mounts, compile ARM32 shims
#      + patched rbp-audio-{xz,rx3} + DirectFB, and package Prime 4 EngineX Dual OS tarballs
#
# Usage:
#   ./tools/get-firmware.sh [output-dir] [options]
#
# Examples:
#   ./tools/get-firmware.sh extracted/ --target=xz
#   ./tools/get-firmware.sh extracted/ --target=rx3
#   ./tools/get-firmware.sh extracted/ --target=all
#   ./tools/get-firmware.sh extracted/ --target=xz --download-only
#
# Options:
#   --target=MODEL   Target firmware(s): xz, rx3, or all (interactive menu if omitted on TTY)
#   --download-only  Download firmware + extract AES key(s) only (skip build)
#   --skip-build     Alias for --download-only
#   --skip-key       Download & unzip firmware zip(s) only (skip GPL & build)
#   --key-only       Extract AES key(s) from GPL archive only (skip build)
#   --force-key      Re-download GPL archives even if key file exists
#   --keep-gpl-tmp   Keep temporary unpacked GPL files in <output-dir>/.gpl-tmp-<model>
#   -h, --help       Show this help
set -eu

GPL_PAGE_URL="https://www.pioneerdj.com/en/support/open-source-code-distribution/gnu-open-source-license/"

# Official XDJ-RX3 v1.20 firmware + GPL source archives:
RX3_FW_URL="https://downloads.support.alphatheta.com/firmwares/all-in-one-dj-systems/XDJ-RX3/XDJ-RX3_v120.zip"
RX3_GPL_PART0_URL="https://files.microcms-assets.io/assets/3b9e29ce734e49babfedb3f8d1e728e3/f7f69f5f428841898c6d98f9976c23bb/A9BEE4F7-6932-4E11-8D9F-5288F5F79EC2.zip"
RX3_GPL_PART1_URL="https://files.microcms-assets.io/assets/3b9e29ce734e49babfedb3f8d1e728e3/5b39b9d79cc747c2b31ff39e22074bad/57CB205B-D45A-4143-BC09-22D8400074C2.zip"
RX3_GPL_LTIB_URL="https://files.microcms-assets.io/assets/3b9e29ce734e49babfedb3f8d1e728e3/2f135c9d3358435db4d4177bd1227d8e/012B9233-2FBD-4556-A8D2-A19D4DDDC8A5.zip"

# Official XDJ-XZ v1.26 firmware + GPL source archives:
XZ_FW_URL="https://downloads.support.alphatheta.com/firmwares/all-in-one-dj-systems/XDJ-XZ/XDJXZ_v126.zip"
XZ_GPL_PART0_URL="https://files.microcms-assets.io/assets/3b9e29ce734e49babfedb3f8d1e728e3/c111011dece644809c0b8fb98cd48bc3/CDBEF6FF-4AEB-4CC2-93FE-16B8D8EC9132.zip"
XZ_GPL_PART1_URL="https://files.microcms-assets.io/assets/3b9e29ce734e49babfedb3f8d1e728e3/3936f89830bb4eebaf486b2d4a632112/B42B6EDE-945B-418A-A9DF-E954C8D501ED.zip"
XZ_GPL_LTIB_URL="https://files.microcms-assets.io/assets/3b9e29ce734e49babfedb3f8d1e728e3/9d561d3f6eb14fa09b69cc8de88ff8a7/EDC0270D-DE11-4F2F-BAC5-301126684B69.zip"

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname "$0")" && pwd)"
REPO_ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)"
export PATH="$REPO_ROOT/.cache/bin:$HOME/.cargo/bin:/usr/local/cargo/bin:$PATH"

DEST="."
DEST_SET=0
TARGET=""
SKIP_FW=0
SKIP_KEY=0
SKIP_BUILD=0
FORCE_KEY=0
KEEP_GPL_TMP=0

for arg in "$@"; do
    case "$arg" in
        --target=*)     TARGET="${arg#*=}" ;;
        --download-only|--skip-build) SKIP_BUILD=1 ;;
        --skip-key)     SKIP_KEY=1; SKIP_BUILD=1 ;;
        --key-only)     SKIP_FW=1; SKIP_BUILD=1 ;;
        --force-key)    FORCE_KEY=1 ;;
        --keep-gpl-tmp) KEEP_GPL_TMP=1 ;;
        -h|--help)
            sed -n '2,25p' "$0" | sed 's/^# \?//'
            exit 0
            ;;
        -*)
            echo "!! unknown option: $arg" >&2
            exit 2
            ;;
        *)
            if [ "$DEST_SET" -eq 0 ]; then
                DEST="$arg"
                DEST_SET=1
            else
                echo "!! unexpected positional argument: $arg" >&2
                exit 2
            fi
            ;;
    esac
done

if [ -z "$TARGET" ]; then
    if [ -t 0 ]; then
        echo "Select target Pioneer firmware to download/build:"
        echo "  1) XDJ-XZ  (v1.26)"
        echo "  2) XDJ-RX3 (v1.20)"
        echo "  3) All     (XDJ-XZ + XDJ-RX3 unified Dual OS bundle)"
        printf "Choice [1-3, default 3]: "
        read -r CHOICE || CHOICE="3"
        case "$CHOICE" in
            1) TARGET="xz" ;;
            2) TARGET="rx3" ;;
            ""|3) TARGET="all" ;;
            *) echo "!! invalid choice: $CHOICE" >&2; exit 2 ;;
        esac
    else
        TARGET="all"
    fi
fi

case "$TARGET" in
    rx3|xz|all) ;;
    *)
        echo "!! invalid --target='$TARGET'. Expected rx3, xz, or all." >&2
        exit 2
        ;;
esac

mkdir -p "$DEST"
DEST="$(CDPATH= cd -- "$DEST" && pwd)"

ensure_system_deps() {
    if [ "$SKIP_BUILD" -eq 0 ]; then
        if ! "$REPO_ROOT/scripts/build-dualboot-prime4.sh" --check >/dev/null 2>&1 || [ ! -x "$REPO_ROOT/.cache/bin/fluxcomp" ]; then
            if [ "$(id -u)" -eq 0 ]; then
                echo "[+] checking/installing missing build dependencies & DirectFB/fluxcomp cache..."
                "$REPO_ROOT/scripts/build-enginex-prime4.sh" --install-deps
            elif command -v sudo >/dev/null 2>&1; then
                echo "[+] requesting sudo to install missing build dependencies..."
                sudo "$REPO_ROOT/scripts/build-enginex-prime4.sh" --install-deps
            else
                echo "!! missing dependencies; run as root or install packages via scripts/build-enginex-prime4.sh --install-deps" >&2
                exit 1
            fi
        fi
    else
        MISSING_DL=""
        for cmd in unzip bzip2 tar python3 openssl; do
            command -v "$cmd" >/dev/null 2>&1 || MISSING_DL="$MISSING_DL $cmd"
        done
        if ! command -v curl >/dev/null 2>&1 && ! command -v wget >/dev/null 2>&1; then
            MISSING_DL="$MISSING_DL curl"
        fi
        if [ -n "$MISSING_DL" ]; then
            if [ "$(id -u)" -eq 0 ] && command -v apt-get >/dev/null 2>&1; then
                echo "[+] installing missing download tools:$MISSING_DL ..."
                DEBIAN_FRONTEND=noninteractive apt-get update -qq
                # shellcheck disable=SC2086
                DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $MISSING_DL
            elif command -v sudo >/dev/null 2>&1 && command -v apt-get >/dev/null 2>&1; then
                # shellcheck disable=SC2086
                sudo DEBIAN_FRONTEND=noninteractive apt-get update -qq && sudo DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends $MISSING_DL
            else
                echo "!! missing required tools:$MISSING_DL" >&2
                exit 1
            fi
        fi
    fi
}

ensure_system_deps

download_file() {
    url="$1"
    out="$2"
    tmp="$out.part"
    if command -v curl >/dev/null 2>&1; then
        if [ -f "$tmp" ]; then
            curl -L --fail -C - --progress-bar -o "$tmp" "$url"
        else
            curl -L --fail --progress-bar -o "$tmp" "$url"
        fi
    elif command -v wget >/dev/null 2>&1; then
        wget -c -O "$tmp" "$url"
    else
        echo "!! need curl or wget" >&2
        return 1
    fi
    mv -f "$tmp" "$out"
}

verify_key_candidate() {
    cand="$1"
    upd="${2:-}"

    [ -f "$cand" ] && [ -s "$cand" ] || return 1

    # Effective key is first line, >= 31 bytes (matches tools/rx3dec).
    first_len="$(head -n 1 "$cand" | tr -d '\r\n' | wc -c | awk '{print $1}')"
    if [ "${first_len:-0}" -lt 31 ]; then
        return 1
    fi

    # If .UPD, openssl and python3 are available, cryptographically verify sector 64 == CD001.
    if [ -n "$upd" ] && [ -f "$upd" ] && command -v openssl >/dev/null 2>&1 && command -v python3 >/dev/null 2>&1; then
        python3 - "$cand" "$upd" <<'PY'
import subprocess, sys

key_path, upd_path = sys.argv[1], sys.argv[2]
with open(key_path, "rb") as f:
    raw = f.read()

first_line = raw.split(b"\n", 1)[0]
key = bytearray(32)
n = min(len(first_line), 31)
key[:n] = first_line[:n]
key_hex = bytes(key).hex()
iv_hex = (64).to_bytes(4, "little").ljust(16, b"\x00").hex()

with open(upd_path, "rb") as f:
    f.seek(64 * 512)
    sector = f.read(512)

if len(sector) != 512:
    sys.exit(1)

proc = subprocess.run(
    ["openssl", "enc", "-aes-256-cbc", "-d", "-nopad", "-K", key_hex, "-iv", iv_hex],
    input=sector,
    capture_output=True,
)
if proc.returncode != 0 or proc.stdout[1:6] != b"CD001":
    sys.exit(1)
PY
        return $?
    fi

    return 0
}

scrape_gpl_urls() {
    # Fallback: parse live AlphaTheta GPL page in case asset hashes rotate.
    page_tmp="$1"
    section="$2"
    prefix="$3"
    if command -v curl >/dev/null 2>&1; then
        curl -fsSL "$GPL_PAGE_URL" -o "$page_tmp" || return 1
    elif command -v wget >/dev/null 2>&1; then
        wget -q -O "$page_tmp" "$GPL_PAGE_URL" || return 1
    else
        return 1
    fi
    command -v python3 >/dev/null 2>&1 || return 1
    python3 - "$page_tmp" "$section" "$prefix" <<'PY'
import re, sys
with open(sys.argv[1], "r", encoding="utf-8", errors="ignore") as f:
    html = f.read()
section = re.escape(sys.argv[2])
prefix = sys.argv[3].lower()
m = re.search(rf'<h3[^>]*>\s*{section}\s*</h3>(.*?)<h3>', html, re.I | re.S)
if not m:
    sys.exit(1)
links = re.findall(r'<a[^>]+href=["\']([^"\']+)["\'][^>]*>(.*?)</a>', m.group(1), re.I | re.S)
for href, label in links:
    lbl = re.sub(r'\s+', ' ', label).strip()
    if prefix in lbl.lower() or "ltib_patch" in lbl.lower():
        print(f"{lbl}\t{href.strip()}")
PY
}

find_and_verify_key() {
    search_root="$1"
    upd="$2"

    OLD_IFS_FIND="$IFS"
    IFS='
'
    for cand in $(find "$search_root" -type f \( -name 'aes256.key' -o -name '*aes256*.key' \) 2>/dev/null | sort); do
        if verify_key_candidate "$cand" "$upd"; then
            IFS="$OLD_IFS_FIND"
            printf '%s\n' "$cand"
            return 0
        fi
    done
    IFS="$OLD_IFS_FIND"
    return 1
}

unpack_archive_file() {
    archive="$1"
    out_dir="$2"
    mkdir -p "$out_dir"

    case "$archive" in
        *.tar.gz|*.tgz)
            tar -xzf "$archive" -C "$out_dir" 2>/dev/null || return 1
            ;;
        *.tar.bz2|*.tbz2)
            tar -xjf "$archive" -C "$out_dir" 2>/dev/null || return 1
            ;;
        *.tar.xz|*.txz)
            tar -xJf "$archive" -C "$out_dir" 2>/dev/null || return 1
            ;;
        *.tar)
            tar -xf "$archive" -C "$out_dir" 2>/dev/null || return 1
            ;;
        *.zip)
            unzip -oq "$archive" -d "$out_dir" 2>/dev/null || return 1
            ;;
        *.squashfs|*.sqsh)
            if command -v unsquashfs >/dev/null 2>&1; then
                unsquashfs -f -d "$out_dir" "$archive" >/dev/null 2>&1 || return 1
            elif command -v 7z >/dev/null 2>&1; then
                7z x -y -o"$out_dir" "$archive" >/dev/null 2>&1 || return 1
            else
                return 1
            fi
            ;;
        *.cramfs|*.img|*.cpio)
            if command -v 7z >/dev/null 2>&1; then
                7z x -y -o"$out_dir" "$archive" >/dev/null 2>&1 && return 0
            fi
            if [ "$(id -u)" -eq 0 ] && mount -t cramfs -o loop,ro "$archive" "$out_dir" 2>/dev/null; then
                tmp_copy="${out_dir}_copy"
                mkdir -p "$tmp_copy"
                cp -a "$out_dir/." "$tmp_copy/" 2>/dev/null || true
                umount "$out_dir" 2>/dev/null || true
                rm -rf "$out_dir"
                mv "$tmp_copy" "$out_dir"
                return 0
            fi
            return 1
            ;;
        *)
            return 1
            ;;
    esac
    return 0
}

RX3_ROOTFS_READY=""
XZ_ROOTFS_READY=""

prepare_model_firmware() {
    model="$1"

    if [ "$model" = "xz" ]; then
        MODEL_LABEL="XDJ-XZ (v1.26)"
        FW_URL="$XZ_FW_URL"
        ZIP_NAME="XDJXZ_v126.zip"
        UPD_N1="XDJXZ.UPD"
        UPD_N2="XDJ-XZ.UPD"
        KEY_OUT="$REPO_ROOT/keys/xz-aes256.key"
        GPL_PART0_URL="$XZ_GPL_PART0_URL"
        GPL_PART1_URL="$XZ_GPL_PART1_URL"
        GPL_LTIB_URL="$XZ_GPL_LTIB_URL"
        GPL_PREFIX="pioneerdj_xdj_xz"
        GPL_SECTION="XDJ-XZ"
        ISO_PATH="$DEST/XDJXZ.iso"
        ISO_DIR="$DEST/XDJXZ"
        ROOTFS_DIR="$DEST/XDJXZ-rootfs"
    else
        MODEL_LABEL="XDJ-RX3 (v1.20)"
        FW_URL="$RX3_FW_URL"
        ZIP_NAME="XDJ-RX3_v120.zip"
        UPD_N1="XDJRX3.UPD"
        UPD_N2="XDJ-RX3.UPD"
        KEY_OUT="$REPO_ROOT/keys/aes256.key"
        GPL_PART0_URL="$RX3_GPL_PART0_URL"
        GPL_PART1_URL="$RX3_GPL_PART1_URL"
        GPL_LTIB_URL="$RX3_GPL_LTIB_URL"
        GPL_PREFIX="pioneerdj_xdj_rx3"
        GPL_SECTION="XDJ-RX3"
        ISO_PATH="$DEST/XDJRX3.iso"
        ISO_DIR="$DEST/XDJRX3"
        ROOTFS_DIR="$DEST/XDJRX3-rootfs"
    fi

    echo
    echo "========================================================================="
    echo "[+] Processing $MODEL_LABEL"
    echo "========================================================================="

    # Step 1: Download & unzip firmware (.UPD)
    if [ "$SKIP_FW" -eq 0 ]; then
        OUT="$DEST/$ZIP_NAME"
        if [ -f "$OUT" ]; then
            echo "[=] $OUT already exists, skipping firmware download"
        else
            echo "[+] downloading $FW_URL"
            download_file "$FW_URL" "$OUT"
        fi
        echo "[+] sha256: $(sha256sum "$OUT" 2>/dev/null | awk '{print $1}')"
        echo "[+] unzipping $OUT -> $DEST"
        if command -v unzip >/dev/null 2>&1; then
            unzip -o "$OUT" -d "$DEST" >/dev/null
        else
            echo "!! unzip not found; install unzip" >&2
            exit 1
        fi
    fi

    UPD_FILE="$(find "$DEST" -maxdepth 3 -type f \( -iname "$UPD_N1" -o -iname "$UPD_N2" \) 2>/dev/null | head -n 1 || true)"
    [ -n "$UPD_FILE" ] && echo "[+] firmware UPD: $UPD_FILE"

    # Step 2: Obtain & verify AES key from AlphaTheta GPL archives
    if [ "$SKIP_KEY" -eq 0 ]; then
        NEED_KEY=1
        if [ "$FORCE_KEY" -eq 0 ] && [ -f "$KEY_OUT" ]; then
            if verify_key_candidate "$KEY_OUT" "$UPD_FILE"; then
                echo "[=] $KEY_OUT already exists and is valid, skipping GPL download"
                NEED_KEY=0
            else
                echo "[!] existing $KEY_OUT failed verification, re-extracting from GPL archives"
            fi
        fi

        if [ "$NEED_KEY" -eq 1 ]; then
            command -v unzip >/dev/null 2>&1 || { echo "!! unzip is required" >&2; exit 1; }
            command -v tar   >/dev/null 2>&1 || { echo "!! tar is required" >&2; exit 1; }
            command -v bzip2 >/dev/null 2>&1 || { echo "!! bzip2 is required" >&2; exit 1; }

            GPL_TMP="$DEST/.gpl-tmp-$model"
            GPL_ZIPS="$GPL_TMP/zips"
            GPL_PARTS="$GPL_TMP/parts"
            GPL_SRC="$GPL_TMP/src"
            GPL_NESTED="$GPL_TMP/nested"
            mkdir -p "$GPL_ZIPS" "$GPL_PARTS" "$GPL_SRC" "$GPL_NESTED"

            echo "[+] fetching $MODEL_LABEL GPL source archives for $(basename "$KEY_OUT") ..."

            PART0_ZIP="$GPL_ZIPS/${GPL_PREFIX}.tar.bz2.00.zip"
            PART1_ZIP="$GPL_ZIPS/${GPL_PREFIX}.tar.bz2.01.zip"

            if ! { [ -f "$PART0_ZIP" ] || download_file "$GPL_PART0_URL" "$PART0_ZIP"; } || \
               ! { [ -f "$PART1_ZIP" ] || download_file "$GPL_PART1_URL" "$PART1_ZIP"; }; then
                echo "[!] direct GPL link failed; querying $GPL_PAGE_URL ..."
                SCRAPED="$(scrape_gpl_urls "$GPL_TMP/gpl_page.html" "$GPL_SECTION" "$GPL_PREFIX" || true)"
                LIVE_P0="$(printf '%s\n' "$SCRAPED" | awk -F'\t' -v p="$GPL_PREFIX" 'index(tolower($1), p ".tar.bz2.00"){print $2; exit}')"
                LIVE_P1="$(printf '%s\n' "$SCRAPED" | awk -F'\t' -v p="$GPL_PREFIX" 'index(tolower($1), p ".tar.bz2.01"){print $2; exit}')"
                LIVE_LTIB="$(printf '%s\n' "$SCRAPED" | awk -F'\t' '/ltib_patch/{print $2; exit}')"
                [ -n "$LIVE_P0" ] && GPL_PART0_URL="$LIVE_P0"
                [ -n "$LIVE_P1" ] && GPL_PART1_URL="$LIVE_P1"
                [ -n "$LIVE_LTIB" ] && GPL_LTIB_URL="$LIVE_LTIB"
                [ -f "$PART0_ZIP" ] || download_file "$GPL_PART0_URL" "$PART0_ZIP"
                [ -f "$PART1_ZIP" ] || download_file "$GPL_PART1_URL" "$PART1_ZIP"
            fi

            echo "[+] unzipping GPL archive parts..."
            unzip -oq "$PART0_ZIP" -d "$GPL_PARTS"
            unzip -oq "$PART1_ZIP" -d "$GPL_PARTS"

            PARTS_LIST="$(find "$GPL_PARTS" -type f -name "${GPL_PREFIX}.tar.bz2.*" | sort)"
            if [ -z "$PARTS_LIST" ]; then
                echo "!! could not find ${GPL_PREFIX}.tar.bz2.* inside downloaded zips" >&2
                exit 1
            fi

            echo "[+] reassembling & extracting ${GPL_PREFIX}.tar.bz2.* (this may take a minute)..."
            OLD_IFS_PARTS="$IFS"
            IFS='
'
            # shellcheck disable=SC2086
            cat $PARTS_LIST | tar --warning=no-unknown-keyword -xjf - -C "$GPL_SRC"
            IFS="$OLD_IFS_PARTS"

            FOUND_KEY="$(find_and_verify_key "$GPL_SRC" "$UPD_FILE" || true)"

            if [ -z "$FOUND_KEY" ]; then
                echo "[+] searching nested archives/images inside unpacked GPL tree..."
                NEST_IDX=0
                CANDIDATE_ARCHIVES="$(find "$GPL_SRC" -type f \( \
                    -name '*.tar.gz' -o -name '*.tgz' -o -name '*.tar.bz2' -o -name '*.tbz2' \
                    -o -name '*.tar.xz' -o -name '*.txz' -o -name '*.tar' -o -name '*.zip' \
                    -o -name '*.squashfs' -o -name '*.sqsh' -o -name '*.cramfs' -o -name '*.cpio' \
                \) 2>/dev/null | awk '{
                    p = tolower($0)
                    if (p ~ /(pdj|rx3|xz|rootfs|fs|patch|etc|usr|local|key|app)/) print "0 " $0;
                    else print "1 " $0;
                }' | sort | cut -d' ' -f2-)"

                OLD_IFS="$IFS"
                IFS='
'
                for arch in $CANDIDATE_ARCHIVES; do
                    [ -f "$arch" ] || continue
                    NEST_IDX=$((NEST_IDX + 1))
                    SUB_OUT="$GPL_NESTED/n_$NEST_IDX"
                    if unpack_archive_file "$arch" "$SUB_OUT"; then
                        FOUND_KEY="$(find_and_verify_key "$SUB_OUT" "$UPD_FILE" || true)"
                        if [ -n "$FOUND_KEY" ]; then
                            break
                        fi
                    fi
                done

                if [ -z "$FOUND_KEY" ]; then
                    DEEP_ARCHIVES="$(find "$GPL_NESTED" -type f \( \
                        -name '*.tar.gz' -o -name '*.tgz' -o -name '*.tar.bz2' -o -name '*.tbz2' \
                        -o -name '*.tar.xz' -o -name '*.txz' -o -name '*.tar' -o -name '*.zip' \
                        -o -name '*.squashfs' -o -name '*.sqsh' -o -name '*.cramfs' -o -name '*.cpio' \
                    \) 2>/dev/null | sort)"
                    for arch2 in $DEEP_ARCHIVES; do
                        [ -f "$arch2" ] || continue
                        NEST_IDX=$((NEST_IDX + 1))
                        SUB_OUT2="$GPL_NESTED/n_$NEST_IDX"
                        if unpack_archive_file "$arch2" "$SUB_OUT2"; then
                            FOUND_KEY="$(find_and_verify_key "$SUB_OUT2" "$UPD_FILE" || true)"
                            if [ -n "$FOUND_KEY" ]; then
                                break
                            fi
                        fi
                    done
                fi
                IFS="$OLD_IFS"
            fi

            if [ -z "$FOUND_KEY" ]; then
                echo "[+] checking ltib_patch.tar.gz..."
                LTIB_ZIP="$GPL_ZIPS/ltib_patch.tar.gz.zip"
                if download_file "$GPL_LTIB_URL" "$LTIB_ZIP" 2>/dev/null; then
                    unzip -oq "$LTIB_ZIP" -d "$GPL_PARTS"
                    for lt in "$GPL_PARTS"/ltib_patch*; do
                        [ -f "$lt" ] || continue
                        unpack_archive_file "$lt" "$GPL_NESTED/ltib" || true
                    done
                    FOUND_KEY="$(find_and_verify_key "$GPL_NESTED/ltib" "$UPD_FILE" || true)"
                fi
            fi

            if [ -z "$FOUND_KEY" ]; then
                echo "!! $(basename "$KEY_OUT") was not found automatically inside the unpacked GPL tree." >&2
                echo "   Temp files kept at: $GPL_TMP" >&2
                exit 1
            fi

            mkdir -p "$(dirname "$KEY_OUT")"
            cp -f "$FOUND_KEY" "$KEY_OUT.tmp"
            chmod 600 "$KEY_OUT.tmp"
            mv -f "$KEY_OUT.tmp" "$KEY_OUT"

            if [ -n "$UPD_FILE" ] && command -v openssl >/dev/null 2>&1 && command -v python3 >/dev/null 2>&1; then
                echo "[+] OK: extracted & cryptographically verified $KEY_OUT (sector 64 CD001 OK)"
            else
                echo "[+] OK: extracted $KEY_OUT (from $FOUND_KEY)"
            fi

            if [ "$KEEP_GPL_TMP" -eq 0 ]; then
                echo "[+] cleaning up temporary GPL files ($GPL_TMP)..."
                rm -rf "$GPL_TMP"
            else
                echo "[=] keeping temporary GPL files at $GPL_TMP"
            fi
        fi
    fi

    # Step 3a: Decrypt & unpack ISO/cramfs/gui/pdj/settings if building
    if [ "$SKIP_BUILD" -eq 0 ] && [ -n "$UPD_FILE" ] && [ -f "$KEY_OUT" ]; then
        RX3DEC_BIN="$REPO_ROOT/tools/rx3dec/target/release/rx3dec"
        if [ ! -x "$RX3DEC_BIN" ]; then
            echo "[+] building tools/rx3dec..."
            (cd "$REPO_ROOT/tools/rx3dec" && cargo build --release)
        fi

        if [ ! -s "$ISO_PATH" ]; then
            echo "[+] decrypting $UPD_FILE -> $ISO_PATH..."
            "$RX3DEC_BIN" "$UPD_FILE" "$KEY_OUT" "$ISO_PATH"
        else
            echo "[=] $ISO_PATH already exists, skipping rx3dec"
        fi

        if [ ! -f "$ISO_DIR/images/rootfs.cramfs" ]; then
            echo "[+] extracting $ISO_PATH -> $ISO_DIR..."
            7z x -y "$ISO_PATH" -o"$ISO_DIR" >/dev/null
        else
            echo "[=] $ISO_DIR already extracted"
        fi

        if [ ! -f "$ROOTFS_DIR/lib/libc.so.6" ]; then
            echo "[+] extracting rootfs.cramfs (pure Python, no loop mount needed) -> $ROOTFS_DIR..."
            rm -rf "$ROOTFS_DIR"
            python3 "$REPO_ROOT/tools/uncramfs.py" "$ISO_DIR/images/rootfs.cramfs" "$ROOTFS_DIR"
        else
            echo "[=] $ROOTFS_DIR base rootfs already present"
        fi

        if [ ! -d "$ROOTFS_DIR/root/gui/pset" ] && [ -f "$ISO_DIR/images/gui.tar.gz" ]; then
            echo "[+] extracting images/gui.tar.gz -> $ROOTFS_DIR/root/gui..."
            mkdir -p "$ROOTFS_DIR/root/gui"
            tar -xzf "$ISO_DIR/images/gui.tar.gz" -C "$ROOTFS_DIR/root/gui"
        fi

        if [ ! -f "$ROOTFS_DIR/root/pdj/rbp" ] && [ -f "$ISO_DIR/images/pdj.tar.gz" ]; then
            echo "[+] extracting images/pdj.tar.gz -> $ROOTFS_DIR/root..."
            mkdir -p "$ROOTFS_DIR/root/pdj"
            tar -xzf "$ISO_DIR/images/pdj.tar.gz" -C "$ROOTFS_DIR/root"
        fi

        if [ -f "$ISO_DIR/images/settings.tar.gz" ] && [ ! -d "$ROOTFS_DIR/root/settings" ]; then
            echo "[+] extracting images/settings.tar.gz..."
            FIRST_ENT="$(tar -tzf "$ISO_DIR/images/settings.tar.gz" 2>/dev/null | head -n 1 || true)"
            case "$FIRST_ENT" in
                settings/*|./settings/*)
                    tar -xzf "$ISO_DIR/images/settings.tar.gz" -C "$ROOTFS_DIR/root"
                    ;;
                *)
                    mkdir -p "$ROOTFS_DIR/root/settings"
                    tar -xzf "$ISO_DIR/images/settings.tar.gz" -C "$ROOTFS_DIR/root/settings"
                    ;;
            esac
        fi

        if [ "$model" = "xz" ]; then
            XZ_ROOTFS_READY="$ROOTFS_DIR"
        else
            RX3_ROOTFS_READY="$ROOTFS_DIR"
        fi
    fi
}

case "$TARGET" in
    xz)  prepare_model_firmware xz ;;
    rx3) prepare_model_firmware rx3 ;;
    all)
        prepare_model_firmware xz
        prepare_model_firmware rx3
        ;;
esac

# -----------------------------------------------------------------------------
# Step 3b: Compile shims, patched rbp-audio, DirectFB & package EngineX bundle
# -----------------------------------------------------------------------------
if [ "$SKIP_BUILD" -eq 0 ] && { [ -n "$XZ_ROOTFS_READY" ] || [ -n "$RX3_ROOTFS_READY" ]; }; then
    echo
    echo "[+] starting unified Prime 4 (EngineX Dual OS Switch) build..."

    if ! "$REPO_ROOT/scripts/build-dualboot-prime4.sh" --check >/dev/null 2>&1; then
        if [ "$(id -u)" -eq 0 ]; then
            echo "[+] installing missing Ubuntu build dependencies..."
            "$REPO_ROOT/scripts/build-enginex-prime4.sh" --install-deps
        else
            echo "!! missing build dependencies; run as root first:" >&2
            echo "   sudo ./scripts/build-enginex-prime4.sh --install-deps" >&2
            exit 1
        fi
    fi

    if [ ! -d "$REPO_ROOT/.cache/directfb-1.4.16" ] && command -v git >/dev/null 2>&1; then
        echo "[+] caching DirectFB 1.4 source tree (.cache/directfb-1.4.16)..."
        mkdir -p "$REPO_ROOT/.cache"
        git clone --depth 1 --branch directfb-1.4 https://github.com/deniskropp/DirectFB.git \
            "$REPO_ROOT/.cache/directfb-1.4.16" || true
    fi

    BUILD_ARGS=""
    [ -n "$XZ_ROOTFS_READY" ]  && BUILD_ARGS="$BUILD_ARGS --xz=$XZ_ROOTFS_READY"
    [ -n "$RX3_ROOTFS_READY" ] && BUILD_ARGS="$BUILD_ARGS --rx3=$RX3_ROOTFS_READY"

    echo "[+] compiling shims, patched rbp-audio, DirectFB & packaging EngineX bundle..."
    # shellcheck disable=SC2086
    "$REPO_ROOT/scripts/build-enginex-prime4.sh" $BUILD_ARGS

    echo
    echo "========================================================================="
    echo "DONE! Files ready to download and copy to Denon Prime 4:"
    echo "  - EngineX Dual OS bundle: $REPO_ROOT/deploy/prime4-enginex/prime4-enginex-rkb.tar.gz -> /data/enginex/rkb"
    [ -n "$XZ_ROOTFS_READY" ]  && echo "  - XDJ-XZ rootfs:          $REPO_ROOT/deploy/prime4-enginex/xz-run.tar.gz            -> /data/xz-run"
    [ -n "$RX3_ROOTFS_READY" ] && echo "  - XDJ-RX3 rootfs:         $REPO_ROOT/deploy/prime4-enginex/rbx3-run.tar.gz          -> /data/rbx3-run"
    echo
    echo "Quick deploy to Prime 4:"
    echo "  scp deploy/prime4-enginex/*.tar.gz root@<IP_PRIME4>:/data/"
    echo "  ssh root@<IP_PRIME4> 'mkdir -p /data/enginex/rkb && \\"
    echo "    ([ ! -f /data/xz-run.tar.gz ]   || { mkdir -p /data/xz-run   && tar -xzpf /data/xz-run.tar.gz   -C /data/xz-run; }) && \\"
    echo "    ([ ! -f /data/rbx3-run.tar.gz ] || { mkdir -p /data/rbx3-run && tar -xzpf /data/rbx3-run.tar.gz -C /data/rbx3-run; }) && \\"
    echo "    tar -xzpf /data/prime4-enginex-rkb.tar.gz -C /data/enginex/rkb && \\"
    echo "    chown -R 0:0 /data/enginex/rkb /data/xz-run /data/rbx3-run 2>/dev/null; \\"
    echo "    rm -f /data/xz-run.tar.gz /data/rbx3-run.tar.gz /data/prime4-enginex-rkb.tar.gz && \\"
    echo "    enginex-rkb-switch validate'"
    echo "========================================================================="
else
    echo
    echo "Next:"
    echo "  ./tools/get-firmware.sh $DEST --target=$TARGET"
fi
