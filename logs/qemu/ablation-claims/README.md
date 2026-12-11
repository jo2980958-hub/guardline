# One safeguard removed at a time (11 Dec 2026, x86_64 QEMU/KVM, 1 GB)

Each row takes one claim, removes the one thing that claim rests on, and runs the same test against the shipped
design and the comparison. The comparisons are never installed: `tools/build-ablation.sh` builds the binaries into
`build-qnx-ablate/`, and `GL_ABLATE_NO_CAP=1 tools/qemu/make_ifs_P20.sh` builds the image. The shipped image is the
boot-policy IFS (`tools/qemu/make_ifs_P20.sh` with `tools/qemu/make_qsti_secpol.sh`'s policy; its build file is
identical to the one used for `../boot-policy/`). Binaries under test run under SLM in their secpol types, the way
`secpol-start.sh` runs them; `tests/qemu/ablate-slm.sh` swaps only the estopd binary, its user or its arguments.

| claim | removed | test | shipped | removed |
|---|---|---|---|---|
| only the panel may restart the machine (`guardline/reset`, checked per message) | the ability check (`GL_ABLATE_RESET_ABILITY`) | after an e-stop press and release, the vision process (`zonewatch_t`) and root each send reset | 0 of 10 restarted ("this process is not allowed to do that"); the panel 5 of 5 | **10 of 10 restarted** (vision 5, root 5) |
| a one-channel e-stop fault latches until a full press and release | the latch (`GL_ABLATE_MISMATCH_LATCH`) | one channel opens alone and closes again, the other never moves (a welded contact); the panel acknowledges and resets | 0 of 10 restarted, `FAULT estop-mismatch` held, ack refused | **10 of 10 restarted** with one channel dead |
| estopd runs as uid 1051 | the user (`<SLM:user>0:1050</SLM:user>`, same binary and type) | code inside estopd (`tests/qemu/probe_preload.c`, `LD_PRELOAD`) tries what a compromised driver would want | 0 of 6 allowed | **5 of 6 allowed** (read `/etc/shadow`; write the zone file, its own binary, the SLM config; create a file in `/usr/bin`, enough to swap a binary. Writing the running `zonewatch` gave "Resource busy") |
| the policy is compiled into the boot image | the policy (same image, same disk, built without it; guardline started by `target/start-qemu.sh`) | while estopd restarts, root loops `resmgr_attach("/dev/estop")` for 6 s; then root sends reset after an e-stop | 0 of 2,966 attaches; reset refused | **2,976 of 2,976 attaches**; reset restarted the cell |
| `procnto -P 20` caps a login at 19 | the cap (same policy image without `-P 20`) | a login (uid 1000) starts 4 loops that ask for FIFO 63 and spin 3 s while the cell runs | asks refused, loops at 10; 0 of 8 stops for a late permit (5 stayed in `RUN`, 3 stopped for the clip's pedestrian) | loops at 63; **8 of 8 stopped `heartbeat-late`**: the camera was starved |

Every stop in the last row released the relays; the stop path (65-70) sits above anything a login can get. With the
cap gone *and* estopd's stop path lowered to 62 (`GL_ESTOPD_ARGS="-v -t 150 -P 62 -i 62 -S 62"`), the same loops
starved the driver too and the relay watchdog's monostable released the relays in 4 of 6 trials (the coil line in the
other 2); 6 of 6 released (`cap-no-cap-stop-path-62.log`).

A login (uid 1000) could not take `/dev/estop` on either image: its `resmgr_attach` is refused without the policy
too (no pathspace ability) and the node is 1050:1050 0660. What the boot policy adds is that root is refused as well.

## Found by the probe

The first `ablation_root.sh` run (`root-probe-before-groups-fix.txt`) showed the shipped estopd, uid 1051, could
read `/etc/shadow`: SLM leaves its own supplementary group 0 on every child. `target/slm-guardline-qemu-secpol.xml`
now gives each non-root component `<SLM:groups>` with its own group only; after that estopd holds group 1050 and the
read is refused (`root-probe.txt`). The cell reached `RUN` and every run below used the fixed config.

## Files

| file | what |
|---|---|
| `reset.jsonl` | `tests/qemu/ablation_claims.py reset`, 5 trials per identity per design (`tests/qemu/ablation_claims.sh`) |
| `latch.jsonl` | `tests/qemu/ablation_claims.py latch`, 5 trials per channel per design |
| `root-probe.txt`, `root-probe-before-groups-fix.txt` | `tests/qemu/ablation_root.sh` |
| `policy-boot-policy.txt`, `policy-no-policy.txt` | `tests/qemu/ablation_policy.sh` on each image (the second has 2,973 identical "ATTACHED" lines trimmed) |
| `cap-with-cap.log`, `cap-no-cap.log`, `cap-no-cap-stop-path-62.log` | `tests/qemu/ablation_cap.sh`; first line of each is the image's procnto arguments |
| `slm-starts.txt` | the SLM component lines and secpol types for every swap |

Reset trials wait until estopd reports `reset ready` (three clear frames, nothing active) before the write, so a
refusal is the ability check and not the clip's pedestrian. A "restarted" trial is one where the state right after
the write was `RUN power-permitted`; a few of those stopped again within the next second for the pedestrian
(`relays_energised_after_1s` false), on both designs.
