#!/bin/sh
# Build the comparison estopd binaries used by tests/qemu/ablation*.sh. Each is the
# shipped source with ONE safeguard compiled out. They go to build-qnx-ablate/ and
# are never in the install manifest.
#   estopd-stopside   GL_ABLATE_STOP_SIDE: a vision process that dies is not a stop and
#                     there is no permit deadline (run with -t 600000): a camera that
#                     can only ever say "stop"
#   estopd-noresetab  GL_ABLATE_RESET_ABILITY: reset and acknowledge no longer check the
#                     guardline/reset ability, so any client that can write /dev/estop
#                     (the vision process included) may restart the machine
#   estopd-nolatch    GL_ABLATE_MISMATCH_LATCH: a one-channel e-stop fault clears as soon
#                     as both channels agree again, so a welded contact passes
set -e
cd "$(dirname "$0")/.."
ARCH=${ARCH:-x86_64}
for v in STOP_SIDE:stopside RESET_ABILITY:noresetab MISMATCH_LATCH:nolatch; do
    flag=${v%%:*}; name=${v##*:}
    cmake -S . -B build-qnx-ablate -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-$ARCH.cmake \
          -DGL_BUILD_PANEL=OFF -DGL_BUILD_VISION=OFF "-DCMAKE_C_FLAGS=-D_QNX_SOURCE -DGL_ABLATE_$flag" >/dev/null
    cmake --build build-qnx-ablate --target estopd -j2 >/dev/null
    cp build-qnx-ablate/estopd "build-qnx-ablate/estopd-$name"
    echo "built build-qnx-ablate/estopd-$name (GL_ABLATE_$flag)"
done
