#!/bin/sh
# Permit side against stop side, on the QNX target, as root, gpiosim running.
#
#   sh ablation.sh OUT.jsonl TRIALS /path/to/stopside/estopd [/path/to/estopd]
#
# For each fault (vision crash, vision hang, camera stall) and each trial, estopd is
# started fresh and tests/qemu/failsafe.py injects the fault while the cell runs,
# then watches the relays for GL_WATCH_S (default 5 s):
#   permit-side  the installed estopd, -t 150: a missing permit or a closed
#                descriptor is a stop
#   stop-side    the GL_ABLATE_STOP_SIDE build with -t 600000: the camera can only
#                ever send "stop", the way a detector bolted onto a machine usually is
# Each record gets "design" added. The installed estopd is left running at the end.
OUT=$1; N=${2:-5}; ABL=$3; CTL=${4:-estopd}
HERE=$(dirname "$0")
export GL_WATCH_S=${GL_WATCH_S:-5}
run() { # design estopd-path args fault
    slay -f estopd >/dev/null 2>&1; sleep 1
    GL_ESTOPD=$2 GL_ESTOPD_ARGS="$3" python3 "$HERE/failsafe.py" /tmp/abl-one.jsonl 1 "$4" >/dev/null
    sed "s/^{/{\"design\": \"$1\", /" /tmp/abl-one.jsonl >> "$OUT"; rm -f /tmp/abl-one.jsonl
}
for f in vision-crash vision-hang camera-stall; do
    i=0
    while [ $i -lt "$N" ]; do
        run permit-side "$CTL" "-o -v -t 150" $f
        run stop-side "$ABL" "-o -v -t 600000" $f
        i=$((i + 1))
    done
done
slay -f estopd >/dev/null 2>&1; slay -f zonewatch >/dev/null 2>&1; sleep 1
estopd -o -v >/tmp/estopd.log 2>&1 &
