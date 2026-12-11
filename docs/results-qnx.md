# Results on QNX 8.0 (x86_64 QEMU)

Measured 13 Nov 2026 on the QNX SDP 8.0 quick-start image (`uname`: QNX 8.0.0 x86pc x86_64) under
QEMU with KVM, 4 vCPUs and 2 GB, on the same Intel Core Ultra 7 155H as the host results. Other
virtual machines were running on that host at the same time. These are virtual-machine numbers:
they show how the QNX processes, priorities and fail-safes behave, not what a Pi 5 or an
industrial PC would measure. Raw logs are in `logs/qemu/`. Scripts are in `tests/qemu/`.

The camera is real: the Sensor Framework's `file_camera` plays `data/courtyard.mp4` (real
pedestrians, 768x576, 10 fps, 40 s), and `zonewatch` takes frames through libcamapi in event mode,
exactly as it would from a camera.

## Build

All five processes and the three test programs build for x86_64 and aarch64le with no warnings
(`-Wall -Wextra`). `secpolcompile` accepts the policy. The first build of the C processes stopped on one error and
had nine warnings, and the first full build could not find the camera header; all fixed. The logs
are in `logs/qnx-build/`.

The unit tests pass on the target: core 21/21, core inputs 16/16, vision 14/14. One vision test, the
ffmpeg file source, is skipped on QNX because frames come from libcamapi there
(`logs/qemu/unit-tests.txt`).

## Same clip, same decisions as the host

`tests/qemu/replay-camera.sh` against `tests/test_replay.py` on the host, one pass of the clip, with a
simulated operator pressing reset every 100 ms (`logs/qemu/replay-2/`):

| | Host (Linux, ffmpeg) | QNX (camapi) |
|---|---|---|
| Frames analysed | 400 | 400 |
| Zone entries while running | 4 (frames 177, 249, 283, 332) | 4 (frames 177, 249, 283, 332) |
| Stops | 4 | 4 |
| Frames with a person in the zone answered with RUN | 0 | 0 |
| Frames where "occupied" agrees | | 400 of 400 |
| Frames where the person count agrees | | 400 of 400 |

The first QNX run (`replay-1/`) agreed on 392 of 400 frames and on the person count in only 144. The
clip had gone in as ARGB bytes, and the camera service delivers the stored bytes as BGR8888, so
red, green and blue were rotated (`logs/qemu/camera-colour/`). The clip is now written as BGRA.

Over three passes (1,200 frames, `latency-idle/`): 15 entries while running, 15 stops, 0 frames
with a person in the zone answered with RUN, and back to RUN 15 times. Inference sometimes ran
past the 100 ms frame interval, so the camera skipped 3 frames, and the frame numbers after that
are 3 behind the host's.

## Fail-safes

`tests/qemu/failsafe.py`, 20 trials per fault, each injected with the machine in RUN and zonewatch
watching the clip. Times run from just before the signal to the moment the relay model released,
on CLOCK_MONOTONIC (`logs/qemu/failsafe/`):

| Fault | Released | Why | First-out cause | Median | Max |
|---|---|---|---|---|---|
| Camera service frozen (SIGSTOP `sensor`) | 20 of 20 | coil line LOW | heartbeat-late | 236 ms | 262 ms |
| Vision hangs (SIGSTOP `zonewatch`) | 20 of 20 | coil line LOW | heartbeat-late | 156 ms | 200 ms |
| Vision crashes (SIGKILL `zonewatch`) | 20 of 20 | coil line LOW | vision-closed | 2.2 ms | 3.6 ms |
| Driver killed (SIGKILL `estopd`) | 20 of 20 | watchdog monostable expired | (driver gone) | 46 ms | 50 ms |
| Driver killed, current QEMU config (`gpiosim -w 120`), 14 Nov | 3 of 3 | watchdog monostable expired | (driver gone) | 115 ms | 116 ms |

The 20-trial rows were measured with the 50 ms relay-model hold. QEMU now runs gpiosim with a
120 ms hold (see "Relay watchdog on a loaded host"), so on QEMU a killed driver releases in about
114 ms (`logs/qemu/failsafe/r4-driverkill-visionhang.jsonl`: 112, 115, 116 ms; vision hang in
the same run 154, 181, 193 ms). On the board the hold is the hardware monostable's, sized for
about 50 ms; not measured.

The heartbeat deadline is 200 ms after the last good permit. A hang lands somewhere in a 100 ms
frame interval, so it stops 100 to 200 ms later. A frozen camera also lets the frame already in
hand finish inference and be permitted, which adds up to one inference time. A crash does not
wait for any deadline, because the kernel closes the dead process's descriptor and estopd's
`io_close_ocb` stops at once. After each driver kill, the restarted estopd came up
`STOPPED power-up` (20 of 20).

## Supervision (SLM)

`tests/qemu/slm_restart.py`, with the whole system started by `target/start-qemu.sh`
(`logs/qemu/slm/`). Each process was SIGKILLed in turn, three rounds:

- Every kill was followed by a restart: estopd after 1.0, 2.0 and 2.0 s, guardpanel after 2.0, 4.0
  and 4.0 s, zonewatch after 1.0 and 2.0 s. SLM backs off between repeated restarts.
- The third zonewatch kill came 32 s after the first, and SLM did not restart it. Its default
  recovery limit is 2 restarts a minute (`slm -R`). With no vision process the machine stays
  stopped and the panel says so (`panel-after-zonewatch-gave-up.png`).
- After every estopd restart the state was `STOPPED power-up`. In the two rounds where zonewatch
  was still running, it reconnected on its own within 0.05 s of the new estopd starting.

## Running without root

The quick-start image has no security policy and locks abilities, so the split is done by hand
(`tests/qemu/privilege.sh`, `logs/qemu/privilege/`). estopd starts as root, attaches
`/dev/estop`, creates `guardline/vision` and `guardline/reset` for the root domain only, denies and
locks every other ability, and switches to uid 1050. `/dev/estop` is then `1050:1050 rw-rw----`.
(Superseded by the boot-image policy, 11 Dec: `logs/qemu/boot-policy/`.)

| Who | Result |
|---|---|
| uid 1050, no guardline ability: `estopctl reset` | refused, "not allowed" (EPERM) |
| uid 1050 given `guardline/reset` by `on -A`: `estopctl reset` | reaches the safety logic, refused because no vision process is connected |
| uid 1050, no ability: `estopctl stop` | reaches the driver (stop needs no ability) |
| uid 2000, not in group 1050: `estopctl stop` | refused at open |
| uid 1050, camera group 521, no ability: zonewatch | cannot claim the vision channel, 0 permits accepted |
| uid 1050 given `guardline/vision`: zonewatch | claims the channel, 30 of 30 permits accepted |

The first attempt failed: estopd switched user first, and a non-root process may not change its
abilities (EPERM). It now drops abilities while still root. A restarted estopd that asked for the
abilities with different domain flags got EEXIST, because abilities outlive their creator; it now
looks the existing one up.

## Latency, frame to stop line (tracelogger)

`tests/qemu/latency-trace.sh`: three passes of the clip with tracelogger recording user events
only. zonewatch runs at priority 20 round-robin, the camera service at 21, estopd at 55/60/62 FIFO (these runs predate the 14 Nov change: estopd is now 55 dispatch, 65 timer pulses, 66 inputs, 70 stall watchdog).
For each stop caused by a zone entry, `tools/kev_to_latency.py` finds the frame, the decision, the
permit, the coil write and the relay change on one kernel clock (`latency-idle/`, `latency-load8/`).

| | Idle | 8 busy loops at priority 10 on 4 CPUs |
|---|---|---|
| Zone entries while running → stops | 15 → 15 | 11 → 11 |
| Frames with a person in the zone answered with RUN | 0 | 0 |
| Times the machine got back to RUN | 15 | 12 |
| Frame interval, median | 100 ms | 100 ms |
| Frames the camera skipped (of about 1,200) | 3 | 35 |
| Inference per frame, median / p99 / max | 74 / 114 / 126 ms | 84 / 150 / 162 ms |
| Camera timestamp → zonewatch has the frame, median / max (zone stops) | 1.0 / 61 ms | 21 / 94 ms |
| Camera timestamp → coil line written, median / max (zone stops) | 94 / 154 ms | 114 / 207 ms |
| Decision → estopd has the permit (devctl), median / max | 0.015 / 0.11 ms | 0.016 / 0.07 ms |
| Permit received → relay model released, median / max | 0.012 / 0.036 ms | 0.014 / 0.019 ms |

Under the same kind of load on Linux, inference fell to a 357 ms median and the machine never
reached RUN (docs/results.md). On QNX the vision process sits above the load, so inference slowed
only a little, the frame rate held and the guard kept working. The time from camera to frame in
hand is the frame waiting while the previous frame is still in inference.

Not measured here: the camera's own exposure and transfer time (a file camera has none), relay
release time and the machine's stopping time. All of them add to T in S = K × T + C.

A first loaded run failed: the camera service was left at its default priority 10, so it competed
with the busy loops and `camera_open` failed (`latency-load8-camera-at-prio10-failed/`).
`target/start-qemu.sh` now starts it at 21.

## Unprivileged SCHED_FIFO 63 attack (14 Nov 2026)

The attack: as uid 1000 (`qnxuser`, from its ssh shell), 4 busy loops at `on -p 63f` for 2 s
while the machine is in RUN (`tests/qemu/spin.c`, driver `tests/qemu/fifo63_attack.sh`). 63 is
the highest priority QNX gives a process without the priority ability. Raw lines:
`logs/qemu/fifo63/`. Host load average during the runs: 11 to 70 (other VMs and builds).

**Root cause.** Every part of the stop path was at or below 63: estopd's dispatch thread 55, its
timer pulses (heartbeat deadline, watchdog tick) 60, its input thread 62, and on QEMU the relay
model too (gpiosim at 60, its hold-expiry pulse at 63, which does not preempt a FIFO 63 thread
that is already running). With a spinner on every vCPU nothing in guardline ran until the
spinners ended. The deadline pulse was queued but not handled; the gpiosim monostable could not
expire either, so the coils stayed energised for the whole attack. On a real board the
monostable is hardware and would have dropped the relays after 50 ms of missing kicks; on QEMU
the model of it starved with everything else.

**Fix.** The stop path now sits above 63: timer pulses 65, input thread 66, and a new
`estop-sentinel` thread at 70 that wakes every tick on an absolute `clock_nanosleep` and runs the
deadline check itself (`gld_timer`), so a stalled dispatch thread cannot hold power. The driver
lock is `PTHREAD_PRIO_INHERIT`, so a preempted holder is lifted to 70 until it lets go. The
sentinel does not kick the relay watchdog; the kick stays on the dispatch path, so if dispatch
is stuck the monostable still drops the relays. gpiosim runs at 72 (it stands in for hardware).
Priorities above 63 need the priority ability: root has it, `estopd_drop_privileges` keeps it,
and `target/secpol/guardline.secpol` grants `priority:1-70` to estopd and `priority:1-72` to
gpiosim (compiled with secpolcompile; not booted, see below). `procnto -P` was not changed:
no rebuilt image was booted for this run.

| Build | Trials | Relays held for the whole 2 s attack | Ended in `FAULT relay-feedback` | Stop after first spinner start |
|---|---|---|---|---|
| earlier build (`before-r2build.log`) | 12 (1 void) | 3 | 3 | 241 to 3,329 ms |
| new build, burst launch (`burst-launch-r4.log`, 14 Nov) | 10 (1 void: zone already occupied) | 0 | 0 | 118 to 181 ms after the last spinner start (9 of 9 valid) |

The burst-launch row replaces an earlier first table row (`after-stoppath-above63.log`, 194 to
1,832 ms), which measured a partial load: those spinners were started one by one from the qnxuser
ssh shell at priority 10, which zonewatch (20) starves, so the last spinner often started seconds
after the first and the run was mostly 1 to 3 spinners.
`tests/qemu/fifo63_attack.sh` now forks the spinners from a launcher that itself runs at FIFO 63
(`on -p 63f sh -c ...`): all 4 started within 0 to 2 ms in every trial, each reported
`pol=FIFO prio=63` from `sched_getparam`, uid 1000, and the relays released 118 to 181 ms after
the last one started (first-out heartbeat-late in all 9). `SELF=1` makes each spinner raise
itself with `sched_setscheduler` instead, which prints a refusal when a priority cap applies. To measure the
deadline itself, `tests/qemu/hbmon.c` runs as root at 80 during the attack and records the
oldest permit seen while the relays were energised. New build, 13 trials
(`after-hbmon.log`): worst 200 ms, never above the 200 ms heartbeat bound; 2 trials stayed in
RUN throughout with permits at most 189 ms old (the zone was clear and vision kept up). The same
monitor on the old build (`before-hbmon.log`) also stayed at about 200 ms, because hbmon's reads
of `/dev/estop` lend estopd the monitor's priority 80; so hbmon does not test the old build
fairly, and the table above is the before/after comparison.

## Relay watchdog on a loaded host

gpiosim models the relay monostable with a 50 ms hold. A loaded host deschedules the vCPU that
runs estopd's 10 ms tick for longer than that, the model drops the relays while estopd still
drives the coils, and estopd latches `FAULT relay-feedback` (the safe direction, but the demo
locks up). On QEMU only, `target/slm-guardline-qemu.xml` now starts gpiosim with `-w 120`: 120 ms
plus one 10 ms tick still releases inside the 200 ms budget. The Pi 5 path is unchanged: there
the monostable is a hardware part sized on the board (`slm-guardline-pi5.xml` does not start
gpiosim). In the 25 attack trials on the new build at host load 24 to 70, no trial ended in
`FAULT relay-feedback`; on the old build 3 of 12 did.

## Replay parity under host load

`tools/replay_parity.py` now matches frames on the clip frame, computed from the camera's
capture stamp ((t_ns - first t_ns) / 100 ms at 10 fps), and reports frames the QNX run skipped as
"skipped" instead of as disagreements (`--align counter` gives the old matching). The recorded
runs give the same numbers as before (replay-2: 400 of 400). `tests/test_replay_parity.py` drops
38 frames from the replay-2 log, as the loaded review run did: clip-aligned 362 of 362 agree,
counter-aligned 244 of 362.

A frame lost before the first delivered one shifts the whole clip index, which the stamp
alignment cannot see (the loaded review-3 run started one clip frame late and scored 390 of 399).
The tool now tries the second log at offsets -3 to +3 (`--offset-window N`), keeps the one with
the most "occupied" agreements (ties: smallest shift), reports it as the start offset, and drops
a final stamp less than half a period after the one before it (a duplicate delivery). The test
starts the replay-2 log 1 and 2 frames late with a duplicate final stamp: offsets +1 and +2
found, 399 of 399 and 398 of 398 agree.

## Secure-policy boot attempt (14 Nov, not working yet)

An IFS with `procnto-smp-instr -P 20` and `secpolpush` of a secure policy (a mkifs build of a
secure quick-start build directory with the priority ability granted to the stock service types)
was booted on QEMU, once on the guardline disk and once on the disk built with that IFS. The
policy loaded ("Loading security policy") in both. On the guardline disk sshd found no user for
uid 0 and no host keys; on the matching disk the network interface never appeared (also with
`-P 21`, so not caused by the lower cap), the image's start scripts named types the policy does
not define (`dhcpcd_t`, `io_usb_t`), and the root console could not fork (`errno 1`). So nothing
guardline was run under the policy, and whether uid 1000 is refused 63 there is **not measured**.
Serial logs: `logs/qemu/secpol-boot/`. Next: build the image with `mkqnximage --secpol=secure`
from the guardline QSTI options so disk and IFS agree, merge `target/secpol/guardline.secpol`
with that policy's type names, and start the attack from an unprivileged type (a setuid'd
process keeps its type and abilities).

## Known noise

- ONNX Runtime prints 629 `Schema error: Trying to register schema ... already registered` lines on
  stderr when the model loads, then loads and runs correctly. The cause is in the QNX packages of
  ONNX Runtime and onnx. The scripts filter it.
- guardpanel prints `XDG_RUNTIME_DIR is invalid` at start-up and then draws normally on Screen.
