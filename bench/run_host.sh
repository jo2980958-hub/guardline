#!/bin/sh
# Reproduce bench/results/host-*.json. Pins the rig and the load to CPUs 2,3.
# Usage: bench/run_host.sh [build_dir]
set -e
B=${1:-build}
OUT=$(dirname "$0")/results
mkdir -p "$OUT"
"$B/latency" -n 200 -C 2,3 -L idle            > "$OUT/host-idle.json"
"$B/latency" -n 200 -C 2,3 -H 8 -L load-8-hogs-on-2-cpus > "$OUT/host-load8.json"
echo "wrote $OUT/host-idle.json $OUT/host-load8.json"
