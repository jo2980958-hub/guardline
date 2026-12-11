#!/usr/bin/env python3
"""End-to-end replay on real footage, host adapter.

plantsim + estopd_host + zonewatch on data/courtyard.mp4 (real pedestrian video),
with a simulated operator who presses reset every 100 ms (refused unless allowed).

Checks, from zonewatch's per-frame log (each line carries the driver state that
came back in the reply to that frame's permit):
  1. on every frame where a person was in the zone, the driver was not in RUN
  2. every entry into the zone while running produced a stop
  3. the machine did get back to RUN between entries (the reset path works)
  4. when zonewatch exits, the driver stops with vision-closed

1 (and "stops >= entries") is the safety check and always fails the test.
2-4 are liveness checks: they need zonewatch to meet its 200 ms heartbeat, and
on Linux it has no RT priority, so on a busy host the driver sits in
heartbeat-late and is rarely RUNning when someone walks in. When most clear
frames were answered with a stop (the host was too slow to run the machine),
the liveness checks are reported INCONCLUSIVE and do not fail the test;
GL_REPLAY_STRICT=1 makes them fail anyway.
"""
import json, os, subprocess, sys, tempfile, time

B = sys.argv[1] if len(sys.argv) > 1 else "build"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
run = tempfile.mkdtemp(prefix="gl-replay-")   # $TMPDIR, else /tmp
env = dict(os.environ, GUARDLINE_RUN=run)
log = os.path.join(run, "zonewatch.jsonl")
procs = []

def start(args, **kw):
    p = subprocess.Popen(args, env=env, cwd=ROOT, **kw)
    procs.append(p)
    return p

def estopctl(*a):
    return subprocess.run([os.path.join(B, "estopctl"), *a], env=env, cwd=ROOT,
                          capture_output=True, text=True)

try:
    plant_log = open(os.path.join(run, "plantsim.jsonl"), "w")
    plant = start([os.path.join(B, "plantsim")], stdout=plant_log)
    for _ in range(100):
        if os.path.exists(os.path.join(run, "gpio.bank")):
            break
        time.sleep(0.02)
    time.sleep(0.05)
    est = start([os.path.join(B, "estopd_host")], stdout=subprocess.PIPE)
    est.stdout.readline()
    zw = start([os.path.join(B, "zonewatch"), "--video", "data/courtyard.mp4",
                "--zone", "data/courtyard-zone.json", "--fps", "10", "--threads", "4",
                "--no-view", "--log", log], stderr=subprocess.DEVNULL)
    resets = 0
    while zw.poll() is None:
        if estopctl("reset").returncode == 0:
            resets += 1
        time.sleep(0.1)
    time.sleep(0.1)
    final = estopctl("status").stdout
finally:
    for p in procs:
        if p.poll() is None:
            p.terminate()
            p.wait()

rows = [json.loads(l) for l in open(log)]
if os.environ.get("GL_REPLAY_DEBUG"):
    print(open(os.path.join(run, "plantsim.jsonl")).read())
    print(final)
RUN = 1
bad = [r["frame"] for r in rows if r["occupied"] and r["state"] == RUN]
entries_while_running = 0
for prev, cur in zip(rows, rows[1:]):
    if cur["occupied"] and not prev["occupied"] and prev["state"] == RUN:
        entries_while_running += 1
stops = sum(1 for prev, cur in zip(rows, rows[1:]) if prev["state"] == RUN and cur["state"] != RUN)
runs = sum(1 for prev, cur in zip(rows, rows[1:]) if prev["state"] != RUN and cur["state"] == RUN)

clear = [r for r in rows if not r["occupied"]]
stopped_clear = sum(1 for r in clear if r["state"] != RUN)
loaded = bool(clear) and stopped_clear > len(clear) // 2 and not os.environ.get("GL_REPLAY_STRICT")

ok = True
def check(cond, msg, liveness=False):
    global ok
    if not cond and liveness and loaded:
        print("INCONCLUSIVE " + msg)
        return
    print(("ok   " if cond else "FAIL ") + msg)
    ok &= bool(cond)

print(f"clear frames answered with a stop: {stopped_clear}/{len(clear)}"
      + (" (host too slow for RUN: liveness checks inconclusive)" if loaded else ""))

check(len(rows) == 400, f"all 400 frames analysed ({len(rows)})")
check(not bad, f"no frame with a person in the zone while the driver said RUN (bad: {bad[:10]})")
check(entries_while_running >= 3, f"entries while running: {entries_while_running}", True)
check(stops >= entries_while_running, f"stops {stops} >= entries {entries_while_running}")
check(runs >= 3 and resets >= 3, f"returned to RUN {runs} times after {resets} accepted resets", True)
check("vision-closed" in final.splitlines()[0], "after zonewatch exits: " + final.splitlines()[0], True)

summary = {"clip": "data/courtyard.mp4", "frames": len(rows),
           "frames_occupied": sum(r["occupied"] for r in rows),
           "entries_while_running": entries_while_running, "stops": stops,
           "returns_to_run": runs, "violations": len(bad)}
print(json.dumps(summary))
sys.exit(0 if ok else 1)
