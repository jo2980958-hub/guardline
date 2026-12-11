#!/bin/sh
# Frame -> stop-line latency on the QNX target, from a tracelogger capture (as root).
#
#   sh latency-trace.sh OUTDIR [passes] [hogs]
#
# Runs tests/qemu/replay-camera.sh (the courtyard clip through camapi, operator
# resetting every 100 ms) for PASSES x 400 frames with zonewatch at priority
# 20 round-robin, as in target/slm-guardline-qemu.xml, while tracelogger
# records only the user-event class. With HOGS > 0, that many busy loops run at
# priority 10 (the default user priority) on all CPUs for the whole run.
# The camera service runs at 21 round-robin (SENSOR_PRIO), just above zonewatch.
# The user events (estopd, gpiosim, zonewatch) are:
#   30 frame in hand (zonewatch)       31 decision, permit about to go (zonewatch)
#    1 permit received (estopd)         2 output lines written (estopd)
#    3 state change (estopd)           20 relays changed (gpiosim)
set -u
OUT=$1; PASSES=${2:-3}; HOGS=${3:-0}
HERE=$(dirname "$0")
mkdir -p "$OUT"
FRAMES=$((PASSES * 400))
SECS=$((PASSES * 40 + 20))
i=0; hogpids=""
while [ $i -lt "$HOGS" ]; do
    on -p 10r sh -c 'while :; do :; done' </dev/null >/dev/null 2>&1 &
    hogpids="$hogpids $!"; i=$((i + 1))
done
tracelogger -n 0 -s $SECS -w -F 1 -F 2 -F 3 -F 4 -F 6 -F 7 -F 8 -f "$OUT/trace.kev" \
    </dev/null >"$OUT/tracelogger.out" 2>&1 &
tl=$!
sleep 1
SENSOR_PRIO=21r sh "$HERE/replay-camera.sh" "$OUT" $FRAMES 20r
[ -n "$hogpids" ] && kill $hogpids
slay -f tracelogger 2>/dev/null
wait $tl 2>/dev/null
echo "passes $PASSES hogs $HOGS ncpu $(pidin info | grep -c '^Processor')" > "$OUT/run.txt"
pidin info | head -5 >> "$OUT/run.txt"
