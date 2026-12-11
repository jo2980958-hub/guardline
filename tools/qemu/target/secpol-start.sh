#!/bin/sh
# On the -P 20 quick-start image, as root: start guardline under the policy
# that the IFS start-up script pushed before any service ran
# (tools/qemu/make_ifs_P20.sh). This script pushes nothing.
# The sensor service starts first (it stays type default), at
# GL_SENSOR_PRIO (default 25r, above the -P 20 user cap) so the camera threads it creates,
# including the ones it recreates when zonewatch reopens the camera, inherit a priority a
# uid-1000 19f burst cannot starve.
# No policy in force (an IFS built without one): `on -T slm_t` fails and
# guardline stays down, so the relays stay open.
S=/usr/share/guardline
slay -f sensor 2>/dev/null; sleep 1
on -A nonroot,allow,inherit,priority:1-31 -p ${GL_SENSOR_PRIO:-25}r sensor -p ${GL_SENSOR_P:-25:29:30:31} -U 521:521 -r /data/share/sensor -c $S/sensor-qemu.conf </dev/null >/dev/null 2>&1 &
waitfor /dev/sensor/camera2 10 || exit 1
on -T slm_t true || { echo "no security policy in force: guardline not started"; exit 1; }
echo "policy in force (pushed by the IFS)"
# -R 120/min: slm default (2/min) abandons zonewatch after 3 quick deaths; each component has backoff="1"
on -T slm_t slm -n /dev/slm-guardline -R 120/min -V $S/slm-guardline-qemu-secpol.xml </dev/null >/tmp/slm-guardline.log 2>&1 &
waitfor /dev/estop 10 && cat /dev/estop
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    [ "$(pidin -P sensor -F %b | wc -l)" -ge 10 ] && break; sleep 1
done
pidin -P sensor -F "%b %p" | tail -n +2 | tr -s ' \n' ' '; echo
# Starting the service above the cap is not enough on its own: a camera reopen recreates the
# file_camera playback threads at 10r/11r. SLM runs sensorwatch (root, sensorwatch_t, 25r),
# which raises them within one 20 ms scan; see sensorwatch/sensorwatch.c.
