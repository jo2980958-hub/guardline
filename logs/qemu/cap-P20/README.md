Priority cap on the quick-start image rebuilt with `procnto ... -P 20` (`tools/qemu/make_ifs_P20.sh`,
dumpifs, swap procnto, mkifs back; boot `GL_IFS=<out>/ifs-P20.bin GL_VM_MEM=1G tools/qemu/boot-qsti.sh`).
2026-11-14 19:38-19:50 GMT, host load ~6-10. No security policy pushed.

Measured (`refusals.txt`):
- `pidin -p 1 arg` shows `-P 20`; ssh and network come up normally on this image.
- uid 1000 (ssh login): `on -p 63f`, `on -p 21f`, `on -p 20f`: "Operation not permitted". 19f and 10f run.
  A spinner raising itself to FIFO 63 with sched_setscheduler: "refused: Operation not permitted".
- guardline's stop path, started by root under SLM: gpiosim 65f, estopd 65f/66f/70f, above the cap.

zonewatch on this image (found 19:50-19:55): the first runs failed with `camera_start_viewfinder failed`
(sensor at uid 521) and `camera_open failed` (sensor as root, /dev/sensor/camera2 root:root 0660). With the
sensor as root, the camera nodes chgrp'd to `sensor` (521), zonewatch still failed at viewfinder start until its
`on` line also got `-A nonroot,allow,inherit,priority:1-30` (`slm-guardline-qemu-P20.xml` here): the camera client
threads inside zonewatch (uid 1050) need a priority above the cap. Then zonewatch ran at 20r and estopd reached RUN.
This is a hand-run configuration on the VM; target/slm-guardline-qemu.xml in the repo is unchanged.

FIFO-19 burst, 8 trials (`logs/qemu/fifo63/p20-burst19.log`, second block, host load ~11), uid 1000, 4 spinners at 19:
- Trials 1-4: STOPPED, first-out `zone-occupied` (the clip's person entered the zone), not heartbeat-late;
  start spread 0.15-2.0 s because the 19f launcher is itself below zonewatch (20).
- Trials 5-8: stayed RUN through the 2 s attack with fresh vision (first-out none).
That is the expected outcome on a -P 20 image: a 19f spinner cannot preempt zonewatch (20) or the stop path
(65-72), so vision keeps running and there is no starvation to stop for. No trial held power with stale
vision, 0 FAULT. The 118-186 ms heartbeat-late stops in the stock-image FIFO-63 table do not apply here.
Not done: the security policy push (types for sensor/zonewatch/estopd, uid 1000 refused on the stop output).
