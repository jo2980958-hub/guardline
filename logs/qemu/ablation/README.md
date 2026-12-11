# Permit side against stop side (11 Dec 2026, x86_64 QEMU, 1 GB, quick-start image without the policy)

`tests/qemu/ablation.sh ablation.jsonl 5 /tmp/abl/estopd /tmp/ctl/estopd`, GL_WATCH_S=5, gpiosim `-w 120 -P 72`,
zonewatch on the courtyard clip through camapi. For every trial estopd is started fresh, the cell is reset to RUN,
the fault is injected, and the relays are watched for 5 s.

| design | binary | vision killed | vision hung | camera frozen |
|---|---|---|---|---|
| permit side (shipped) | `build-qnx-x86_64/estopd`, `-t 150` | 5 of 5 released, 1.51-1.59 ms | 5 of 5, 94-111 ms | 5 of 5, 99-181 ms |
| stop side (comparison) | `tools/build-ablation.sh` (`GL_ABLATE_STOP_SIDE`), `-t 600000` | 0 of 5, still `RUN` after 5 s | 0 of 5 | 0 of 5 |

The comparison build is the same source with two things removed: closing the vision descriptor is no longer a stop,
and there is no permit deadline (the heartbeat range check is lifted so `-t 600000` is accepted). That is a camera
that can only ever say "stop". It is built into `build-qnx-ablate/` and is never in the install manifest.
`target.txt`: uname and the target's memory at the end of the run.
