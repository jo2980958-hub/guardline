#!/usr/bin/env python3
"""Permit cadence in RUN on the QNX target (root, GL_SLM image): how often zonewatch's permits reach estopd.

    python3 permit_cadence.py [seconds]

Gets the machine to RUN (reset as guardpanel_t, the only type holding guardline/reset), then polls
/dev/estop's "last permit N ms ago" every 2 ms. Each drop of N marks a new permit; the gap before it is
the permit interval. A camera stall releases at (last permit) + the -t deadline, so the camera-stall
time can run past the deadline by as much as a frame already in flight at the stall takes to be permitted.
Prints one JSON line: the intervals' count, min, median, p90, max (ms) and the deadline estopd runs with.
"""
import json, re, subprocess, sys, time

sys.path.insert(0, "/tmp")
import failsafe  # noqa: E402  (same helpers: get_to_run, clear_vision_abandoned)

failsafe.SLM = True
secs = float(sys.argv[1]) if len(sys.argv) > 1 else 20
failsafe.clear_vision_abandoned()
if not failsafe.get_to_run():
    print(json.dumps({"error": "never reached RUN"}))
    sys.exit(1)
args = subprocess.run("pidin -p estopd arg", shell=True, capture_output=True, text=True).stdout
m = re.search(r"-t (\d+)", args)
gaps, prev, last_seen = [], None, None
end = time.monotonic() + secs
while time.monotonic() < end:
    st = failsafe.read("/dev/estop")
    if not failsafe.estop_field(st, "state").startswith("RUN"):
        break
    mm = re.search(r"last permit (\d+) ms ago", st)
    if mm:
        ago, now = int(mm.group(1)), time.monotonic()
        t_permit = now - ago / 1000.0
        if last_seen is not None and t_permit - last_seen > 0.010:
            gaps.append((t_permit - last_seen) * 1000.0)
            last_seen = t_permit
        elif last_seen is None:
            last_seen = t_permit
    time.sleep(0.002)
gaps.sort()
q = lambda p: round(gaps[min(len(gaps) - 1, int(p * len(gaps)))], 1) if gaps else None
print(json.dumps({"seconds": secs, "deadline_ms": int(m.group(1)) if m else None, "permits": len(gaps),
                  "interval_min_ms": q(0), "interval_median_ms": q(0.5), "interval_p90_ms": q(0.9),
                  "interval_max_ms": q(1.0) if gaps else None,
                  "state_at_end": failsafe.estop_field(failsafe.read("/dev/estop"), "state")}))
