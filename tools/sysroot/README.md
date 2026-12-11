# tools/sysroot: where guardline's QNX libraries come from

These scripts were vendored on 2026-11-14 from the folder guardline grew up beside, so this repo
builds alone. The only edits were to comments and messages that pointed at that old folder.

`qnx_sysroot.py` pulls QNX packages from repo.oss.qnx.com and lays them out as a cross-compile root.
What guardline takes from it:

| Package | Version | Used by |
|---|---|---|
| onnxruntime | 1.24.4 | zonewatch (YOLOX-tiny inference) |
| camapi + Sensor headers | SDP 8.0 | `vision/qnx/source_camapi.cpp` |
| SDL2 | repo build | guardpanel |
| libc++ (LLVM, `std::__1`) | repo build | zonewatch's C++ runtime |
| opencv | 4.12 | pulled in, not linked by guardline |

Trust model: the repo signing key is pinned, every APKINDEX signature and package hash is checked,
paths are checked on extract, and no package script ever runs.

    for a in x86_64 aarch64le; do
      python3 -I tools/sysroot/qnx_sysroot.py "$a" --root "$HOME/qnx-sysroot-$a"
    done

Roughly 600 MB lands per architecture (default `~/qnx-sysroot-<arch>`), with downloads cached in
`~/.cache/qnx-sysroot` (change with `--cache`). Running it twice changes nothing. None of it is
committed.

Also here:
- `deploy_list.py` reads a built binary's DT_NEEDED entries in Python (it never executes the binary)
  and lists, or tars up, the libraries the target is missing. Feed it `--target-libs` with one of the
  files in `target-libs/`: the sonames of a plain mkqnximage QEMU guest
  (`mkqnximage-qemu-x86_64.txt`), or the `/proc/boot`, `/lib`, `/usr/lib` listing taken from the QSTI
  guest guardline was measured on (`qsti-qemu-x86_64.txt`).
- `cmake/` keeps the general-purpose toolchain files (`qnx-q++.cmake`, `qnx-clang-apk.cmake`,
  `qnx-sysroot.cmake`, `qnx-apk-targets.cmake`). The real build uses guardline's own files in the
  top-level `cmake/`; these stay for quick experiments. Each one takes the sysroot path from a
  variable.

The two-compiler split, in one line each:
- `qcc` (SDP 8.0, GCC 12) builds every C program in guardline: estopd, gpiosim, guardpanel,
  sensorwatch, estopctl.
- zonewatch needs ONNX Runtime, which was built against LLVM's `std::__1`. The SDP's `q++` brings
  QNX's `std::__2`, and mixing the two crashed on model load. So zonewatch is compiled by host
  `clang++` 21 on the sysroot headers and linked by `qcc`. Details in the README under "Build and run".
