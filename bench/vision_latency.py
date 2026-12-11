#!/usr/bin/env python3
"""Person-detected -> stop-line latency with the real vision process in the loop.

Runs plantsim + estopd_host + zonewatch on data/courtyard.mp4 (real footage) at the
clip's real rate, with a simulated operator resetting whenever allowed. For each
stop caused by a zone entry it reports, on CLOCK_MONOTONIC:

  frame_to_decision_ms   frame available -> zonewatch decided "person in zone"
                         (inference + zone test; the camera's own delay is not included)
  decision_to_line_ms    decision -> estopd wrote the coil line LOW
  frame_to_line_ms       the sum

Optional load: --hogs N busy-loop processes; the rig and the hogs share the CPUs
given with --cpus, the relay model gets its own CPU (it stands in for hardware).

Host adapter on Linux, SCHED_OTHER. Not a QNX measurement.
"""
import argparse, json, mmap, os, platform, signal, statistics, subprocess, sys, tempfile, threading, time

ap = argparse.ArgumentParser()
ap.add_argument("--build", default="build")
ap.add_argument("--hogs", type=int, default=0)
ap.add_argument("--cpus", default="2,3")
ap.add_argument("--plant-cpu", default="4")
ap.add_argument("--threads", type=int, default=2)
ap.add_argument("--runs", type=int, default=3, help="passes over the 40 s clip")
ap.add_argument("--label", default="idle")
a = ap.parse_args()

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
B = os.path.join(ROOT, a.build)
cpus = {int(c) for c in a.cpus.split(",")}
K1 = 17
OFF_CHANGED = 8 + 28 * 4 + K1 * 8  # gl_simgpio_t: magic, version, level[28], changed_ns[28]
OFF_LEVEL = 8 + K1 * 4


def pinned(cpuset):
    return lambda: os.sched_setaffinity(0, cpuset)


def one_pass(n):
    run = tempfile.mkdtemp(prefix="gl-vl-", dir="/tmp")
    env = dict(os.environ, GUARDLINE_RUN=run)
    procs = []
    def start(args, cpuset, **kw):
        p = subprocess.Popen(args, env=env, cwd=ROOT, preexec_fn=pinned(cpuset), **kw)
        procs.append(p)
        return p
    log = os.path.join(run, "zw.jsonl")
    drops = []
    try:
        start([os.path.join(B, "plantsim")], {int(a.plant_cpu)}, stdout=subprocess.DEVNULL)
        for _ in range(100):
            if os.path.exists(os.path.join(run, "gpio.bank")):
                break
            time.sleep(0.02)
        est = start([os.path.join(B, "estopd_host")], cpus, stdout=subprocess.PIPE)
        est.stdout.readline()
        hogs = [start([sys.executable, "-c", "while True: pass"], cpus) for _ in range(a.hogs)]
        f = open(os.path.join(run, "gpio.bank"), "rb")
        bank = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        stop = threading.Event()
        def watch():
            last = None
            while not stop.is_set():
                ch = int.from_bytes(bank[OFF_CHANGED:OFF_CHANGED + 8], "little")
                lvl = int.from_bytes(bank[OFF_LEVEL:OFF_LEVEL + 4], "little")
                if ch != last:
                    if lvl == 0 and last is not None:
                        drops.append(ch)
                    last = ch
                time.sleep(0.002)
        t = threading.Thread(target=watch, daemon=True)
        t.start()
        zw = start([os.path.join(B, "zonewatch"), "--video", "data/courtyard.mp4", "--zone",
                    "data/courtyard-zone.json", "--threads", str(a.threads), "--no-view",
                    "--log", log], cpus, stderr=subprocess.DEVNULL)
        while zw.poll() is None:
            subprocess.run([os.path.join(B, "estopctl"), "reset"], env=env, capture_output=True)
            time.sleep(0.1)
        stop.set()
        t.join()
    finally:
        for p in procs:
            if p.poll() is None:
                p.kill()
                p.wait()
    rows = [json.loads(l) for l in open(log)]
    out, infer = [], [r["infer_ms"] for r in rows if r["infer_ms"] > 0]
    gaps = [(b["t_ns"] - a_["t_ns"]) / 1e6 for a_, b in zip(rows, rows[1:])]
    for prev, cur in zip(rows, rows[1:]):
        if cur["occupied"] and not prev["occupied"] and prev["state"] == 1:
            later = [d for d in drops if d >= cur["decided_ns"] - 1000]
            if later and later[0] - cur["decided_ns"] < 1e9:
                out.append({"frame": cur["frame"],
                            "frame_to_decision_ms": (cur["decided_ns"] - cur["t_ns"]) / 1e6,
                            "decision_to_line_ms": (later[0] - cur["decided_ns"]) / 1e6,
                            "frame_to_line_ms": (later[0] - cur["t_ns"]) / 1e6})
    bad = sum(1 for r in rows if r["occupied"] and r["state"] == 1)
    return out, infer, gaps, bad, len(rows)


def stats(v):
    v = sorted(v)
    if not v:
        return {"n": 0}
    q = lambda p: v[min(len(v) - 1, int(round((len(v) - 1) * p)))]
    return {"n": len(v), "min": round(v[0], 3), "median": round(q(0.5), 3), "p90": round(q(0.9), 3),
            "max": round(v[-1], 3)}


entries, infer, gaps, bad, frames = [], [], [], 0, 0
for i in range(a.runs):
    e, inf, g, b, n = one_pass(i)
    entries += e
    infer += inf
    gaps += g
    bad += b
    frames += n
    print(f"pass {i + 1}: {len(e)} entry stops, {b} frames occupied while RUN", file=sys.stderr)

res = {
    "label": a.label,
    "date": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
    "platform": "Linux host adapter (estopd_host + plantsim + zonewatch), NOT QNX",
    "kernel": platform.release(),
    "clip": "data/courtyard.mp4 (real footage, 768x576, 10 fps), passes: %d" % a.runs,
    "cpus_used": a.cpus, "hogs": a.hogs, "onnx_threads": a.threads,
    "frames_analysed": frames,
    "frames_occupied_while_driver_said_run": bad,
    "entry_stops": len(entries),
    "frame_to_decision_ms": stats([x["frame_to_decision_ms"] for x in entries]),
    "decision_to_line_ms": stats([x["decision_to_line_ms"] for x in entries]),
    "frame_to_line_ms": stats([x["frame_to_line_ms"] for x in entries]),
    "inference_ms_all_frames": stats(infer),
    "frame_interval_ms": stats(gaps),
    "note": "line times come from polling the GPIO bank every 2 ms; the timestamp itself is "
            "written by estopd right after the write, so polling does not add to it",
}
print(json.dumps(res, indent=2))
