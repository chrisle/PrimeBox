#!/usr/bin/env python3
"""Pure-Python CramFS unpacker (zero mount -o loop / root / Docker needed).

Used on headless VPS containers where loop-mounting cramfs fails. Preserves
directories, regular files (including sparse zero blocks), symlinks, and POSIX
file modes. Device/FIFO nodes are skipped cleanly when unprivileged.

Usage:
    python3 tools/uncramfs.py <rootfs.cramfs> <output-dir>
"""
from __future__ import annotations

import os
import stat
import struct
import sys
import zlib

CRAMFS_MAGIC = 0x28CD3D45
CRAMFS_PAGE_SIZE = 4096


def unpack_data(img: bytes, offset: int, size: int) -> bytes:
    if size == 0:
        return b""
    nblocks = (size + CRAMFS_PAGE_SIZE - 1) // CRAMFS_PAGE_SIZE
    ptrs = struct.unpack_from(f"<{nblocks}I", img, offset)
    prev_end = offset + nblocks * 4
    out = bytearray()
    remaining = size
    for end in ptrs:
        if end < prev_end or end > len(img):
            raise ValueError(f"Invalid cramfs block pointer {end:#x} (prev {prev_end:#x})")
        chunk_len = min(CRAMFS_PAGE_SIZE, remaining)
        if end == prev_end:
            out.extend(b"\x00" * chunk_len)
        else:
            decompressed = zlib.decompress(img[prev_end:end])
            out.extend(decompressed[:chunk_len])
        remaining -= chunk_len
        prev_end = end
    return bytes(out[:size])


def parse_inode(img: bytes, pos: int) -> tuple[int, int, int, int, int]:
    mode, uid, size_gid, namelen_offset = struct.unpack_from("<HHII", img, pos)
    size = size_gid & 0xFFFFFF
    namelen = (namelen_offset & 0x3F) * 4
    offset = (namelen_offset >> 6) * 4
    return mode, uid, size, namelen, offset


def sanitize_name(raw_name: bytes) -> str:
    name = raw_name.split(b"\x00", 1)[0].decode("utf-8", errors="surrogateescape")
    if not name or name in (".", "..") or "/" in name or "\x00" in name:
        raise ValueError(f"Unsafe cramfs entry name: {name!r}")
    return name


def extract_cramfs(src_path: str, dst_root: str) -> tuple[int, int, int]:
    with open(src_path, "rb") as f:
        img = f.read()

    if len(img) < 76:
        raise ValueError("File too small to be a CramFS image")

    magic, _size, flags, _future, signature = struct.unpack_from("<IIII16s", img, 0)
    if magic != CRAMFS_MAGIC:
        raise ValueError(f"Not a little-endian CramFS image (magic={magic:#x})")
    if not signature.startswith(b"Compressed ROMFS"):
        raise ValueError(f"Unexpected CramFS signature: {signature!r}")

    os.makedirs(dst_root, exist_ok=True)
    # Root inode starts at offset 64 (or shifted root offset if flag bit 10 set)
    root_pos = ((flags >> 16) << 2) if (flags & 0x00000400) else 64
    root_mode, _uid, root_size, _namelen, root_off = parse_inode(img, root_pos)
    if not stat.S_ISDIR(root_mode):
        raise ValueError("CramFS root inode is not a directory")

    counts = [0, 0, 0]  # files, dirs, symlinks
    dir_modes: list[tuple[str, int]] = []

    def walk_dir(dir_offset: int, dir_size: int, out_dir: str) -> None:
        end = dir_offset + dir_size
        pos = dir_offset
        while pos < end:
            mode, _u, size, namelen, offset = parse_inode(img, pos)
            name_bytes = img[pos + 12 : pos + 12 + namelen]
            pos += 12 + namelen
            name = sanitize_name(name_bytes)
            target = os.path.join(out_dir, name)
            ftype = stat.S_IFMT(mode)
            perm = stat.S_IMODE(mode)

            if ftype == stat.S_IFDIR:
                os.makedirs(target, exist_ok=True)
                os.chmod(target, 0o755)
                counts[1] += 1
                if size > 0 and offset > 0:
                    walk_dir(offset, size, target)
                dir_modes.append((target, perm))
            elif ftype == stat.S_IFREG:
                if os.path.lexists(target):
                    os.unlink(target)
                data = unpack_data(img, offset, size) if size > 0 else b""
                with open(target, "wb") as wf:
                    wf.write(data)
                os.chmod(target, perm or 0o644)
                counts[0] += 1
            elif ftype == stat.S_IFLNK:
                link_bytes = unpack_data(img, offset, size)
                link_target = link_bytes.decode("utf-8", errors="surrogateescape")
                if os.path.lexists(target):
                    os.unlink(target)
                os.symlink(link_target, target)
                counts[2] += 1
            else:
                # Special device / FIFO nodes are handled at runtime by fix-dev.sh / tmpfs
                pass

    if root_size > 0 and root_off > 0:
        walk_dir(root_off, root_size, dst_root)

    # Apply restrictive directory modes bottom-up after extraction completes
    for dpath, perm in dir_modes:
        try:
            os.chmod(dpath, perm | 0o700)
        except OSError:
            pass

    return counts[0], counts[1], counts[2]


def main() -> int:
    if len(sys.argv) != 3:
        sys.stderr.write("Usage: uncramfs.py <rootfs.cramfs> <output-dir>\n")
        return 2
    src, dst = sys.argv[1], sys.argv[2]
    files, dirs, symlinks = extract_cramfs(src, dst)
    print(f"[+] uncramfs: extracted {files} files, {dirs} dirs, {symlinks} symlinks -> {dst}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
