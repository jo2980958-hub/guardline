#!/bin/bash
# Rebuild the quick-start IFS with procnto -P 20 (unprivileged threads capped at 19)
# and, given a compiled policy, with that policy built in.
#   tools/qemu/make_ifs_P20.sh <qsti qemu dir> <out dir> [secpol.bin]
# With a policy (tools/qemu/make_qsti_secpol.sh), the image carries it as
# /proc/boot/secpol.bin plus secpolpush, and the IFS start-up script pushes it
# before slm-init starts any service: no process on the system runs before
# the policy. Output: <out>/ifs-P20-secpol.bin (without a policy: ifs-P20.bin).
# The vendor's ifs.build points at their build tree, so the IFS's own files are
# extracted with dumpifs into a flat dir, the versioned .so names get their
# unversioned links back (dumpifs drops links), and bin/ lib/ lib/dll/ pci/ usr/*
# are made to resolve to that flat dir. startup/procnto come from the SDK.
# Boot: GL_IFS=<out>/ifs-P20.bin tools/qemu/boot-qsti.sh
# GL_ABLATE_NO_CAP=1 builds the comparison image for tests/qemu/ablation_cap.sh: the same
# image with procnto's default cap (no -P 20), named ifs-nocap[-secpol].bin. Never shipped.
set -euo pipefail
Q=$1; O=$2; POL=${3:-}; mkdir -p "$O/x" "$O/flat"
source "${QNX_SDP:-$HOME/qnx800}/qnxsdp-env.sh" >/dev/null
[ -f "$Q/output/ifs.bin" ] && [ -f "$Q/output/build/ifs.build" ] || { echo "no QSTI ifs.bin/ifs.build under $Q/output" >&2; exit 1; }
# fail loudly: a half-extracted tree builds an IFS that does not boot
(cd "$O/x" && dumpifs -x -b "$Q/output/ifs.bin" -d "$O/x" >/dev/null)
n=$(find "$O/x" -maxdepth 1 -type f | wc -l)
[ "$n" -ge 50 ] || { echo "dumpifs extracted only $n files from $Q/output/ifs.bin" >&2; exit 1; }
for f in libc.so.6 ldqnx-64.so.2 devb-eide; do
    [ -f "$O/x/$f" ] || { echo "extracted IFS lacks $f" >&2; exit 1; }
done
find "$O/x" -maxdepth 1 -type f -exec cp -p {} "$O/flat/" \;
cd "$O/flat"
for f in *.so.*; do b=${f%%.so.*}.so; [ -e "$b" ] || ln -s "$f" "$b"; done
for d in bin sbin lib dll pci; do ln -sfn . $d; done
mkdir -p usr; for d in bin sbin lib libexec; do ln -sfn .. usr/$d; done
N=ifs-P20; CAP=" -P 20"
[ "${GL_ABLATE_NO_CAP:-0}" = 1 ] && { N=ifs-nocap; CAP=""; }
sed -e "7s#.*#[search=$QNX_TARGET/x86_64/boot/sys:$O/flat]#" \
    -e "s/procnto-smp-instr -mr -d 022 -u 066  -F 2000\$/&$CAP/" \
    "$Q/output/build/ifs.build" > "$O/$N.build"
grep -q "procnto-smp-instr .* -F 2000$CAP\$" "$O/$N.build" || { echo "procnto line not patched (vendor ifs.build changed?)" >&2; exit 1; }
if [ -n "$POL" ]; then
    B=$N; N=$N-secpol
    cp "$POL" "$O/flat/secpol.bin"; cp "$QNX_TARGET/x86_64/bin/secpolpush" "$O/flat/"
    # push before the image's slm-init line; if the push fails the boot goes on, but
    # guardline's start (secpol-start.sh) refuses to run without a policy
    awk '/^ *slm -Vvv \/proc\/boot\/slm.cfg/ && !done {
             print "    display_msg \"---> Loading guardline security policy\""
             print "    secpolpush"; done=1 }
         { print }
         END { if (!done) exit 1 }' "$O/$B.build" > "$O/$N.build" \
        || { echo "no slm-init line in the startup script (vendor ifs.build changed?)" >&2; exit 1; }
    printf '%s\n' '[perms=0444] secpol.bin' '[perms=0555] secpolpush' >> "$O/$N.build"
    # Under a policy, slm refuses a component with no <SLM:type> ("Security type
    # invalid"). The image's own services get `qsti_t`; the five that switch to a
    # service uid at start-up get `qsti_svc_t` (target/secpol/qsti-boot.secpol).
    awk '/<SLM:component name=/ { svc = ($0 ~ /name="(slog2|devb|random|pipe|dumper)"/) }
         { print }
         /^ *<SLM:command[ >]/ { ind = $0; sub(/<.*/, "", ind)
                              print ind "<SLM:type>" (svc ? "qsti_svc_t" : "qsti_t") "</SLM:type>" }' \
        "$Q/output/build/slm.cfg" > "$O/slm.cfg"
    [ "$(grep -c '<SLM:type>qsti_svc_t' "$O/slm.cfg")" -eq 5 ] || { echo "slm.cfg: expected 5 service-uid components" >&2; exit 1; }
    [ "$(grep -c '<SLM:type>' "$O/slm.cfg")" -eq "$(grep -c '<SLM:command[ >]' "$O/slm.cfg")" ] \
        || { echo "slm.cfg: not every component got a type" >&2; exit 1; }
    sed -i "s#^\(\[perms=0444\] slm.cfg=\).*#\1$O/slm.cfg#" "$O/$N.build"
    grep -q "slm.cfg=$O/slm.cfg" "$O/$N.build" || { echo "slm.cfg line not replaced" >&2; exit 1; }
fi
cd "$Q" && mkifs "$O/$N.build" "$O/$N.bin"
# read the new image back: it must list as many files as the vendor's and carry the cap
dumpifs "$O/$N.bin" > "$O/$N.list"
[ "$(grep -c . "$O/$N.list")" -ge 50 ] || { echo "new IFS lists too few files" >&2; exit 1; }
# procnto's arguments sit in the image NUL-separated: ... -F 2000 -P 20
python3 -I -c 'import sys; c=b"-F\x002000\x00-P\x0020\x00" in open(sys.argv[1],"rb").read(); sys.exit(0 if c == (sys.argv[2] != "") else 1)' "$O/$N.bin" "$CAP" \
    || { echo "new IFS: procnto '-P 20' is not as asked (cap '$CAP')" >&2; exit 1; }
if [ -n "$POL" ]; then
    grep -q 'proc/boot/secpol.bin$' "$O/$N.list" && grep -q 'proc/boot/secpolpush$' "$O/$N.list" \
        || { echo "new IFS lacks secpol.bin or secpolpush" >&2; exit 1; }
    echo "policy in the image: $(md5sum < "$POL" | cut -c1-32)"
fi
echo "ok: $O/$N.bin ($n files extracted, ${CAP:-no cap}${POL:+, policy built in})"
