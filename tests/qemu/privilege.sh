#!/bin/sh
# Privilege split without a security policy, on the QNX target (as root).
#
#   sh privilege.sh OUTDIR
#
# estopd starts as root (it attaches /dev/estop and creates the abilities
# guardline/vision and guardline/reset, root domain only: no -o), then drops
# to uid/gid 1050 with -u. The clients run as uid 1050. Each is granted only
# its own guardline ability by `on -A able=...,allow,nonroot` at launch;
# nothing else gives a non-root process either ability.
# Needs gpiosim running and the sensor service on camera unit 2.
set -u
OUT=$1
G=/usr/share/guardline
mkdir -p "$OUT"
exec >"$OUT/privilege.txt" 2>&1
slay -f zonewatch estopd 2>/dev/null; sleep 0.5
estopd -v -u 1050:1050 </dev/null >"$OUT/estopd.out" 2>&1 &
waitfor /dev/estop 5
sleep 0.3
echo "== estopd after start-up"
cat "$OUT/estopd.out"
pidin -p estopd -f aeu 2>/dev/null || pidin -p estopd
ls -l /dev/estop

try() { # label, then the command
    label=$1; shift
    "$@" >/tmp/gl-try.out 2>&1; rc=$?
    echo "-- $label: exit $rc: $(tr '\n' ' ' </tmp/gl-try.out)"
}
echo "== reset (guardline/reset) from uid 1050"
try "uid 1050, no ability" on -u 1050:1050 estopctl reset
try "uid 1050, guardline/reset granted" on -A able=guardline/reset,allow,nonroot -u 1050:1050 estopctl reset
echo "== stop needs no ability, only write access to /dev/estop"
try "uid 1050, no ability" on -u 1050:1050 estopctl stop
try "uid 2000 (not in group 1050)" on -u 2000:2000 estopctl stop
echo "== vision channel (guardline/vision) from uid 1050, camera group 521"
ZW="zonewatch --camera 2 --frames 30 --no-view --zone $G/zones/courtyard-zone.json --model $G/models/yolox_tiny.onnx"
on -u 1050:521 $ZW </dev/null 2>&1 | grep -v "Schema error" | grep zonewatch: | sort | uniq -c
echo "-- uid 1050, no ability: estopd permits $(grep permits /dev/estop)"
on -A able=guardline/vision,allow,nonroot -u 1050:521 $ZW </dev/null 2>&1 | grep -v "Schema error" | grep zonewatch: | sort | uniq -c
echo "-- uid 1050, guardline/vision granted: estopd permits $(grep permits /dev/estop)"
echo "== status"
cat /dev/estop
