#!/bin/sh
# Non-root estopd against the same estopd run as root, on the boot-policy image, as root.
#   sh ablation_root.sh OUTDIR
# Both runs: the shipped binary (/tmp/estopd-shipped) under SLM in estopd_t, dropping to
# estopd_run_t; only <SLM:user> differs (1051:1050 shipped, 0:1050 the comparison).
# tests/qemu/probe_preload.c is loaded into estopd and, 4 s after start, tries what a
# compromised driver would want; nothing is written. Results: OUTDIR/root-probe.txt.
OUT=$1; mkdir -p "$OUT"; R=$OUT/root-probe.txt
for d in "shipped 1051:1050" "as-root 0:1050"; do
    set -- $d
    rm -f "/tmp/probe-$1.txt"
    echo "== $1: estopd as $2" >> "$R"
    sh /tmp/ablate-slm.sh /tmp/estopd-shipped "$2" LD_PRELOAD=/tmp/probe_preload.so "GL_PROBE_OUT=/tmp/probe-$1.txt" >> "$R" 2>&1
    sleep 6
    cat "/tmp/probe-$1.txt" >> "$R" 2>&1 || echo "no probe output" >> "$R"
    grep -E '^(state|first-out)' /dev/estop >> "$R"
done
sh /tmp/ablate-slm.sh /usr/bin/estopd >> "$OUT/slm-starts.txt" 2>&1
