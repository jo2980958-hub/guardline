#!/usr/bin/env python3
"""Steady-RUN soak: does the heartbeat deadline trip with no fault injected?

    python3 hb_soak.py SECONDS

Every 50 ms reads /dev/estop; each new stop is counted by its first-out cause, then
reset is written (refused while the clip's pedestrian is in the zone). Prints a JSON
summary: seconds in RUN, stops by cause.
"""
import json, os, sys, time
dur = float(sys.argv[1]) if len(sys.argv) > 1 else 120
def field(t, k):
    for l in t.splitlines():
        if l.startswith(k):
            return l[len(k):].strip()
    return ""
causes, run_s, prev = {}, 0.0, None
end = time.monotonic() + dur
while time.monotonic() < end:
    t = open("/dev/estop").read()
    st = field(t, "state")
    if st.startswith("RUN"):
        run_s += 0.05
    elif prev is not None and prev.startswith("RUN"):
        c = field(t, "first-out")
        causes[c] = causes.get(c, 0) + 1
    if not st.startswith("RUN"):
        try:
            fd = os.open("/dev/estop", os.O_WRONLY)
            try:
                os.write(fd, b"reset\n")  # EAGAIN while the zone is occupied
            finally:
                os.close(fd)
        except OSError:
            pass
    prev = st
    time.sleep(0.05)
print(json.dumps({"seconds": dur, "approx_run_s": round(run_s, 1), "stops_from_run": causes}))
