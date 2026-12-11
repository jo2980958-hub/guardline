#!/usr/bin/env python3
"""List the apk-sysroot shared libraries a QNX binary needs on a target that lacks them.

    python3 -I deploy_list.py x86_64 build/probe [more binaries...]          # one path per line
    python3 -I deploy_list.py x86_64 build/probe --tar /tmp/probe-libs.tar   # tar of them (flat, symlinks resolved)

Walks DT_NEEDED transitively. With --target-libs FILE (one soname per line, e.g. from
`ls /proc/boot /lib /usr/lib` on the target; target-libs/ has the default mkqnximage QEMU
image), only those names are treated as present and everything else is shipped, taken from
the apk sysroot first and then from the SDP target dirs (libscreen, libpng16, ...).
Without it, any library in the SDP target dirs is assumed present - true for a full image,
not for the minimal mkqnximage one. libc++.so.1/libc++abi.so.1/libunwind.so.1 are always
shipped (the SDP has libc++.so.2 only). Plugins loaded with dlopen (SDL video backends, OpenCV videoio plugins,
gstreamer/ffmpeg modules, the Sensor Framework's dll/ files) are not in DT_NEEDED and
are not listed. ELF headers are parsed in Python; nothing is executed.
"""
import argparse
import os
import struct
import sys
import tarfile


def needed(path):
    """Return the DT_NEEDED names of an ELF64 little-endian file."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
        raise ValueError(f"{path}: not an ELF64 LE file")
    e_phoff, = struct.unpack_from("<Q", data, 0x20)
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 0x36)
    loads, dyn = [], None
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, _, p_offset, p_vaddr, _, p_filesz = struct.unpack_from("<IIQQQQ", data, off)
        if p_type == 1:
            loads.append((p_vaddr, p_offset, p_filesz))
        elif p_type == 2:
            dyn = (p_offset, p_filesz)
    if dyn is None:
        return []

    def v2o(vaddr):
        for va, fo, sz in loads:
            if va <= vaddr < va + sz:
                return fo + (vaddr - va)
        raise ValueError(f"{path}: address {vaddr:#x} not in a PT_LOAD")

    strtab, names = None, []
    for i in range(dyn[1] // 16):
        tag, val = struct.unpack_from("<qQ", data, dyn[0] + i * 16)
        if tag == 0:
            break
        if tag == 5:
            strtab = v2o(val)
        elif tag == 1:
            names.append(val)
    out = []
    for n in names:
        end = data.index(b"\0", strtab + n)
        out.append(data[strtab + n:end].decode())
    return out


ALWAYS_SHIP = {"libc++.so.1", "libc++abi.so.1", "libunwind.so.1"}
# Known dlopen() edges that DT_NEEDED does not show.
IMPLICIT = {"libSDL2-2.0.so.0": ["libSDL3.so.0"]}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("arch", choices=["x86_64", "aarch64le"])
    ap.add_argument("binaries", nargs="+")
    ap.add_argument("--sysroot")
    ap.add_argument("--sdp-target", default=os.environ.get("QNX_TARGET", os.path.expanduser("~/qnx800/target/qnx")))
    ap.add_argument("--target-libs", help="file listing sonames already on the target")
    ap.add_argument("--tar", help="write the libraries (dereferenced, flat) to this tar file")
    a = ap.parse_args()

    sysroot = os.path.expanduser(a.sysroot or f"~/qnx-sysroot-{a.arch}")
    sys_dirs = [os.path.join(sysroot, "usr/lib"), os.path.join(sysroot, "lib")]
    sdp_dirs = [os.path.join(a.sdp_target, a.arch, d) for d in ("lib", "usr/lib")]

    on_target = None
    if a.target_libs:
        with open(a.target_libs) as fh:
            on_target = {ln.strip() for ln in fh if ln.strip() and not ln.startswith("#")}
        sys_dirs = sys_dirs + sdp_dirs
    ship, missing, seen = {}, set(), set()
    todo = []
    for b in a.binaries:
        todo += needed(b)
    while todo:
        so = todo.pop()
        if so in seen:
            continue
        seen.add(so)
        if on_target is not None:
            present = so in on_target
        else:
            present = any(os.path.exists(os.path.join(d, so)) for d in sdp_dirs)
        if present and so not in ALWAYS_SHIP:
            continue
        hit = next((os.path.join(d, so) for d in sys_dirs if os.path.exists(os.path.join(d, so))), None)
        if hit is None:
            missing.add(so)
            continue
        ship[so] = hit
        todo += needed(os.path.realpath(hit)) + IMPLICIT.get(so, [])

    for so in sorted(ship):
        print(ship[so])
    if missing:
        print("# not found in sysroot or SDP: " + " ".join(sorted(missing)), file=sys.stderr)
    total = sum(os.path.getsize(os.path.realpath(p)) for p in ship.values())
    print(f"# {len(ship)} libraries, {total / 1e6:.1f} MB", file=sys.stderr)
    if a.tar:
        with tarfile.open(a.tar, "w") as t:
            for so, p in sorted(ship.items()):
                t.add(os.path.realpath(p), arcname=so)
        print(f"# wrote {a.tar}", file=sys.stderr)


if __name__ == "__main__":
    main()
