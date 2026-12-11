#!/bin/sh
# After secpol-start.sh, as root: who runs in which type and uid, and what the
# policy refuses. Each probe runs in a type with `on -T` (a new process in that
# type, the same rules as the component). Output: logs/qemu/secpol/check.txt
echo "== $(date) policy in force"
pidin -f a_n | grep -e slm_t -e gpiosim -e estopd -e zonewatch -e guardpanel
ps -o pid,uid,gid,comm -e 2>/dev/null | grep -e gpiosim -e estopd -e zonewatch -e guardpanel
ls -l /dev/estop /dev/gpio/
probe() { echo "-- $1"; shift; "$@" 2>&1 | head -3; echo "rc=$?"; }
echo "== the stop output (gpiosim's /dev/gpio: relay coils, watchdog line, plant)"
probe "zonewatch_t reads /dev/gpio/plant"  on -T zonewatch_t cat /dev/gpio/plant
probe "zonewatch_t fakes e-stop channel A closed (/dev/gpio/5)" on -T zonewatch_t sh -c 'echo 0 > /dev/gpio/5'
probe "guardpanel_t reads /dev/gpio/plant" on -T guardpanel_t cat /dev/gpio/plant
echo "== estopd's /dev/estop"
probe "gpiosim_t reads /dev/estop (not a client)" on -T gpiosim_t cat /dev/estop
probe "gpiosim_t sends reset (not a client)" on -T gpiosim_t sh -c 'echo reset > /dev/estop'
probe "zonewatch_t uid 1050 reads /dev/estop (allowed)" on -T zonewatch_t -u 1050:521 sh -c 'head -1 /dev/estop'
probe "untyped uid 1000 reads /dev/estop (mode 0660 1050:1050)" on -u 1000:1000 cat /dev/estop
probe "untyped uid 1000 sends stop" on -u 1000:1000 sh -c 'echo stop > /dev/estop'
echo "== priority"
probe "zonewatch_t uid 1050 asks for FIFO 63 (policy 1-30)" on -T zonewatch_t -u 1050:521 /tmp/spin 1 63
probe "zonewatch_t uid 1050 asks for FIFO 30 (allowed)" on -T zonewatch_t -u 1050:521 /tmp/spin 1 30
probe "guardpanel_t uid 1050 asks for FIFO 30 (no priority ability)" on -T guardpanel_t -u 1050:36 /tmp/spin 1 30
echo "== estop state at the end"; head -3 /dev/estop
