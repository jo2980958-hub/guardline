#!/bin/bash
# Compile guardline's policy for the QEMU quick-start image, to be built into the IFS.
#   tools/qemu/make_qsti_secpol.sh [out]      (default build/secpol-qsti.bin)
# image-types.secpol declares the service types; on the QSTI they are all `default`.
# No -m: once the IFS start-up script has pushed it, a second secpolpush is refused.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=${1:-build/secpol-qsti.bin}; mkdir -p "$(dirname "$out")"
source "${QNX_SDP:-$HOME/qnx800}/qnxsdp-env.sh" >/dev/null
secpolcompile -o "$out" target/secpol/image-types.secpol target/secpol/guardline.secpol target/secpol/qsti-boot.secpol
md5sum "$out"
