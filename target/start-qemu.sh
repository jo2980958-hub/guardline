#!/bin/sh
# Start guardline on the QNX 8.0 x86_64 quick-start image (QEMU), as root.
# Files are where tools/deploy.sh puts them (target/install.manifest);
# /data/share/sensor/guardline.mov comes from tools/make-qemu-clip.sh.
set -e
# Camera: restart the sensor service with our config, so unit 2 plays the
# courtyard clip (only one sensor instance may run).
slay -f sensor 2>/dev/null || true
sleep 1
# at 21 round-robin, above zonewatch (20) and any load at the default 10:
# under load at 10 the camera service starves and camera_open fails
on -A nonroot,allow,inherit,priority:1-30 -p 21r sensor ${SENSOR_U--U 521:521} -r /data/share/sensor -c /usr/share/guardline/sensor-qemu.conf </dev/null >/dev/null 2>&1 &
waitfor /dev/sensor/camera2 10
# gpiosim, estopd, zonewatch and the panel under a second SLM instance
slm -n /dev/slm-guardline -V /usr/share/guardline/slm-guardline-qemu.xml </dev/null >/tmp/slm-guardline.log 2>&1 &
waitfor /dev/estop 10
cat /dev/estop
# press the e-stop (channel A opens, channel B closes):
#   echo 1 > /dev/gpio/5 ; echo 0 > /dev/gpio/6
# release it:
#   echo 0 > /dev/gpio/5 ; echo 1 > /dev/gpio/6
