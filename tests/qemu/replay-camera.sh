#!/bin/sh
# Replay of the courtyard clip through the camera, on the QNX target (as root).
# Same procedure as tests/test_replay.py on the host: zonewatch analyses every
# frame and sends a permit, and a simulated operator asks for a reset every
# 100 ms (estopd refuses unless the zone has been clear long enough).
#
#   sh replay-camera.sh OUTDIR [frames] [zonewatch priority, e.g. 20r]
#
# The file_camera starts the clip at its first frame when a viewfinder starts,
# so restarting the sensor service and then zonewatch aligns frame N of this
# log with frame N of the host log. Needs gpiosim + estopd running.
set -u
OUT=$1; N=${2:-400}; PRIO=${3:-}
G=/usr/share/guardline
mkdir -p "$OUT"
[ -e /dev/estop ] || { echo "start gpiosim and estopd first"; exit 1; }
slay -f zonewatch 2>/dev/null
slay -f sensor 2>/dev/null; sleep 1
# SENSOR_PRIO (e.g. 21r): start the camera service at that priority. Under a
# CPU load at the default priority 10 it must outrank the load, or it starves
# (measured: camera_open failed with 8 busy loops on 4 CPUs).
${SENSOR_PRIO:+on -p $SENSOR_PRIO} sensor -U 521:521 -r /data/share/sensor -c $G/sensor-qemu.conf </dev/null >/dev/null 2>&1 &
waitfor /dev/sensor/camera2 10
estopctl stop >/dev/null 2>&1
cat /dev/estop > "$OUT/estop-before.txt"
RUNPRIO=""
[ -n "$PRIO" ] && RUNPRIO="on -p ${PRIO}"
$RUNPRIO zonewatch --camera 2 --frames "$N" --zone $G/zones/courtyard-zone.json \
    --model $G/models/yolox_tiny.onnx --threads 2 --log "$OUT/zonewatch.jsonl" \
    </dev/null >"$OUT/zonewatch.out" 2>"$OUT/zonewatch.err" &
zw=$!
resets=0; refused=0
while kill -0 $zw 2>/dev/null; do
    if estopctl reset >/dev/null 2>&1; then resets=$((resets+1)); else refused=$((refused+1)); fi
    sleep 0.1
done
sleep 0.2
cat /dev/estop > "$OUT/estop-after.txt"
echo "operator resets accepted $resets refused $refused" > "$OUT/operator.txt"
grep -v "Schema error" "$OUT/zonewatch.err" | grep -v "^\s*$" > "$OUT/zonewatch.err.filtered"
echo "schema-error lines from ORT at load: $(grep -c "Schema error" "$OUT/zonewatch.err")" >> "$OUT/zonewatch.err.filtered"
rm -f "$OUT/zonewatch.err"
uname -a > "$OUT/uname.txt"
