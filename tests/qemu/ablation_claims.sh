#!/bin/sh
# Shipped estopd against one-safeguard-removed builds, on the boot-policy image, as root.
#   sh ablation_claims.sh OUTDIR TRIALS
# Expects in /tmp: estopd-shipped (build-qnx-x86_64/estopd), estopd-noresetab and
# estopd-nolatch (tools/build-ablation.sh), ablate-slm.sh, ablation_claims.py, failsafe.py.
# Each design runs under the same SLM config, uid 1051, estopd_t -> estopd_run_t; only the
# binary differs. At the end the installed /usr/bin/estopd is put back under SLM.
OUT=$1; N=${2:-5}
mkdir -p "$OUT"
run() { # design binary test
    sh /tmp/ablate-slm.sh "$2" >> "$OUT/slm-starts.txt" 2>&1
    python3 /tmp/ablation_claims.py "$3" "$OUT/$3.jsonl" "$N" "$1"
}
run shipped /tmp/estopd-shipped reset
run no-reset-ability /tmp/estopd-noresetab reset
run shipped /tmp/estopd-shipped latch
run no-mismatch-latch /tmp/estopd-nolatch latch
sh /tmp/ablate-slm.sh /usr/bin/estopd >> "$OUT/slm-starts.txt" 2>&1
