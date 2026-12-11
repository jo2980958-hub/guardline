# Boot-time policy, non-root estopd (11 Dec 2026, x86_64 QEMU, 1 GB)

Image: quick-start IFS rebuilt by `tools/qemu/make_ifs_P20.sh <qsti> <out> build/secpol-qsti.bin`
(`procnto -P 20`, policy in the IFS, `secpolpush` before slm-init). Policy:
`tools/qemu/make_qsti_secpol.sh` (image-types + guardline + qsti-boot, no `-m`).

| File | What it shows |
|---|---|
| `policy-at-boot.txt` | policy in the IFS (same cksum as the host build), pushed before slm-init starts anything, root's `secpolpush` refused, every process typed, estopd uid 1051 gid 1050 in `estopd_run_t`, qnxuser refused FIFO 21 / sudo / shadow |
| `restart-squat-qnxuser.txt` | qnxuser loops `resmgr_attach("/dev/estop")` (`tests/qemu/squat.c`) while root kills estopd: 3,983 attempts in 8 s, 0 succeeded; SLM's new estopd is back on `/dev/estop`, `STOPPED power-up` |
| `restart-squat-root.txt` | the same as root of the image (type `qsti_t`): 3,971 attempts, 0 succeeded; qnxuser on `/dev/gpio/msg`, `/dev/slm-guardline`, a new `/dev/estop2`: all refused; qnxuser opens of `/dev/estop` and `/dev/gpio/msg`: Operation not permitted |
| `failsafe-nonroot-estopd.jsonl` | `tests/qemu/failsafe.py 2` (GL_SLM=1): 8 of 8 released (stall 227/231, hang 92/109, crash 1.9/2.8, driver kill 114/118 ms) |
| `after-trials.txt` | after 4 SLM restarts estopd is still uid 1051 in `estopd_run_t`; root's `reset` refused, the same reset from `guardpanel_t` accepted |
| `estop-channels.jsonl` | `tests/qemu/estop_channels.py 3`: 7 valid trials, relays open 0.11-0.21 ms after the pin; one channel alone latches `FAULT estop-mismatch`, cleared only by a full press and release. The two trial-0 records with "never reached RUN" started from a fault left by a manual probe before it was cleared. |
| `camera-stall-10.jsonl` | `GL_SLM=1 failsafe.py OUT 10 camera-stall` (11 Dec, 10:04 UTC, after the H1 re-shoot): 10 of 10 released, all `heartbeat-late` via the coil line. Sorted: 121.6, 131.6, 158.2, 158.2, 171.6, 188.9, 203.7, 206.2, 207.1, 224.0 ms (median 180.3); **6 of 10 under 200 ms**. With `failsafe-nonroot-estopd.jsonl` (227, 231): 6 of 12 on this image under 200 ms, worst 231 ms |
| `permit-cadence.jsonl` | `tests/qemu/permit_cadence.py 15`, 3 runs in RUN on healthy video: a permit every 100 ms median (77-137 ms), estopd `-t 150`. Each run ended `STOPPED zone-occupied` (the clip's pedestrian) |
| `host-load-stall10.txt` | host load during the 10 stalls: load1 3.2-10.0 on 22 CPUs, 26% CPU busy. Not a loaded host |

Why a camera stall can pass 200 ms: estopd stops at last permit + 150 ms (`gl_on_timer`, `core/gl_core.c`).
Release minus 150 ms puts the last permit between 28 ms before and 74 ms after the SIGSTOP: a frame already
captured when the camera froze is still inferred and permitted, and the deadline restarts from that permit.
With a permit every ~100 ms the stall time spreads over about one frame interval centred near 150 ms, so it can
reach about 250 ms whatever the host load. Meeting 200 ms every time needs a shorter in-flight frame
(faster frames or inference); `-t 125` met it but gave false stops on healthy video (README, camera stall).

Vision hang and driver kill, every run under the current QEMU config (estopd `-t 150`, gpiosim `-w 120`, both
since 15 Nov): `failsafe-nonroot-estopd.jsonl` above (hang 92.2, 108.8 ms; driver kill 117.8, 114.0 ms) and the
run recorded for the video (10 Dec, `GL_SLM=1 failsafe.py`, policy pushed by the boot hook), which printed:

    camera-stall  released=True first-out=heartbeat-late    134.3 ms
    vision-hang   released=True first-out=heartbeat-late    149.6 ms
    vision-crash  released=True first-out=vision-closed       2.3 ms
    driver-kill   released=True first-out=(estopd gone)     111.8 ms

Three runs each: hang 92 to 150 ms, driver kill 112 to 118 ms.
The 14 Nov runs in `logs/qemu/failsafe/` used the older 200 ms heartbeat and are not counted here.
