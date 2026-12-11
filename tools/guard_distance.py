#!/usr/bin/env python3
"""Minimum guard distance (ISO 13855, S = K x T + C) from guardline's measured stop times.

    tools/guard_distance.py [--machine-stop-ms N] [--relay-ms N] [run dir ...]

T is the worst case from "a person steps into the zone" to "the coil line drops":
  one frame interval (the person arrives just after a frame was captured)
  + the slowest measured camera-timestamp -> coil-line time in that run (tracelogger, latency.json)
  + relay drop-out time and the machine's own stopping time (not measured here; pass them in).
K = 1600 mm/s and C = 1200 mm are ISO 13855's values for whole-body detection with the
camera watching the floor (parallel approach, detection height 0, so C = 1200 - 0.4 x 0).
The script only reads files already in logs/; it does not touch the target.
"""
import argparse
import json
import os
import statistics

K_MM_PER_S = 1600.0
C_MM = 1200.0
FRAME_MS = 100.0  # 10 fps, docs/results-qnx.md "Frame interval, median"


def run_t(path):
    d = json.load(open(os.path.join(path, "latency.json")))
    lines = [s["camera_to_line"] for s in d["stops"]]
    return len(lines), statistics.median(lines), max(lines)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("runs", nargs="*",
                    default=["logs/qemu/latency-idle", "logs/qemu/latency-load8"])
    ap.add_argument("--machine-stop-ms", type=float, default=0.0)
    ap.add_argument("--relay-ms", type=float, default=0.0)
    a = ap.parse_args()
    extra = a.machine_stop_ms + a.relay_ms
    print(f"ISO 13855: S = K x T + C, K = {K_MM_PER_S:.0f} mm/s, C = {C_MM:.0f} mm")
    print(f"T = frame interval {FRAME_MS:.0f} ms + worst camera->coil + relay {a.relay_ms:g} ms"
          f" + machine stop {a.machine_stop_ms:g} ms")
    for r in a.runs:
        n, med, worst = run_t(r)
        t_ms = FRAME_MS + worst + extra
        s_mm = K_MM_PER_S * t_ms / 1000.0 + C_MM
        print(f"{r}: {n} zone stops, camera->coil median {med:.1f} ms, worst {worst:.1f} ms;"
              f" T = {t_ms:.1f} ms; S = {s_mm:.0f} mm")
    print(f"Each extra ms of relay or machine stopping time adds {K_MM_PER_S / 1000:.1f} mm.")


if __name__ == "__main__":
    main()
