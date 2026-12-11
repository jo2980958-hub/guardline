# Results

All measurements so far are from the **Linux host adapter** (estopd_host + plantsim +
zonewatch), Intel Core Ultra 7 155H, Linux 7.0, ordinary scheduling, 5 November 2026.
**None are QNX measurements.** Raw data in `bench/results/`. Reproduce with
`bench/run_host.sh build` and `bench/vision_latency.py`.

## Driver stop paths (`bench/latency.c`)

The rig and its load are pinned to CPUs 2 and 3. The relay model runs on CPU 4, because it
stands in for hardware. The time is when estopd wrote the coil GPIO LOW, as stamped in the
simulated bank.

| Stop path | Trials | Idle median / p99 / max | Loaded median / p99 / max |
|---|---|---|---|
| Person-in-zone permit → coil line | 200 | 0.015 / 0.050 / 2.4 ms | 0.020 / 0.041 / 0.052 ms |
| Heartbeat deadline → coil line (overshoot past 200 ms) | 100 | 0.011 / 0.12 / 0.19 ms | 0.008 / 0.055 / 0.065 ms |
| Vision process SIGKILL → coil line | 100 | 0.22 / 0.35 / 0.52 ms | 0.15 / 0.33 / 1.9 ms |
| E-stop contacts open → coil line | 200 | 0.063 / 0.14 / 0.30 ms | 0.034 / 0.074 / 0.079 ms |
| estopd SIGKILL → relays released by watchdog | 50 | 45 / 50 / 50 ms | 45 / 50 / 50 ms |

Load: 8 busy-loop processes on the same 2 CPUs. The driver is almost always blocked, and Linux
favours a task that wakes from sleep over a task that never sleeps, so this load barely moves the
driver's numbers. The watchdog row is set by the 50 ms monostable, as designed.

## Vision in the loop (`bench/vision_latency.py`)

zonewatch on `data/courtyard.mp4` (real footage, 10 fps, 3 passes), YOLOX-tiny on ONNX Runtime
with 2 threads, simulated operator resetting whenever allowed. "Captured" is the time the frame
was due on the playback schedule, standing in for a camera's capture time, so the figure includes
decoding as well as inference. The idle column was re-measured on 5 Nov 2026 after that change; the
loaded column is from the earlier run, when the frame was stamped after decoding.

| | Idle | Loaded (8 hogs on the same 2 CPUs) |
|---|---|---|
| Zone entries that caused a stop | 12 | 0 (the machine never reached RUN) |
| Frames with a person in the zone answered with RUN | 0 | 0 |
| Frame captured → "person in zone" decided | median 74 ms, max 109 ms | n/a |
| Decision → coil line | median 0.033 ms, max 0.040 ms | n/a |
| Inference per frame | median 53 ms, max 123 ms | median 357 ms, max 747 ms |
| Frame interval | median 100 ms | median 431 ms |

The loaded column is the important one. Starved of CPU, inference takes longer than the 200 ms
heartbeat deadline, so the driver stops the machine on the deadline every time and never lets it
run. That is the fail-safe outcome. But a guard that is always stopped is a guard that gets
bypassed. On QNX the vision process would get a fixed priority and the load would run below it,
so the question for the QNX runs is whether inference holds its frame rate under the same load.
The QNX runs answer it: [results-qnx.md](results-qnx.md).

Not included: the camera's own exposure and transfer delay (a file is decoded here), relay
mechanical release time, and the machine's own stopping time. All three add to T in
S = K × T + C.

## Bugs the measurements found

- The relay model (plantsim) read the clock before the last watchdog kick, so a kick landing in
  between made `now - kick` wrap around and the model dropped the relays. Each time, estopd latched
  a relay-feedback fault, which is the right response to relays that stop following the output.
  Fixed in the model.
- The bench's load processes inherited the bench's vision socket, so closing it did not release
  the channel and the next vision client got EBUSY. On QNX the same rule holds: `io_close_ocb`
  runs on the last close of an OCB, so a vision process that forks keeps the channel open in the
  child. The client opens with `O_CLOEXEC`, but a plain `fork()` without exec still shares it.
