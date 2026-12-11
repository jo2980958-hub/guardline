#!/usr/bin/env python3
"""Frame -> stop-line latency from a QNX tracelogger capture (tests/qemu/latency-trace.sh).

    traceprinter -f trace.kev > trace.txt        # on the host, from the SDP
    tools/kev_to_latency.py trace.txt [--json OUT]

User events used (all on one kernel time base, ClockCycles):
  30 zonewatch  frame in hand        d0 = frame index, d1 = camera stamp -> in hand, us
  31 zonewatch  decision made        d0 = frame index, d1 = permit flags
   1 estopd     permit received      d0 = seq, d1 = flags
   2 estopd     output lines written d0 = outputs, d1 = state
   3 estopd     state change         d0 = state, d1 = latched cause
  20 gpiosim    relays changed       d0 = coil/wd inputs, d1 = off reason

For every RUN -> STOPPED change whose latched cause is "zone occupied", the
permit that caused it is the last event 1 before the state change, its
decision the last event 31 before that, and the frame the event 30 with the
same index. Reported per stop, in ms:
  camera_to_hand   camera frame timestamp -> zonewatch has the frame (d1 of 30)
  inference        frame in hand -> decision (YOLOX + zone rule)
  ipc              decision -> estopd has the permit (devctl MsgSend)
  driver           permit received -> coil-line write returned (event 2; the
                   write is a MsgSend that gpiosim answers after updating)
  to_relays        permit received -> relay model released (gpiosim event 20)
  camera_to_line   camera frame timestamp -> coil lines written
Also, for every frame: the inference time and the decision -> permit time.
"""
import json, re, sys

LINE = re.compile(r"^t:0x([0-9a-fA-F]+)\s+CPU:(\d+)\s+USREVENT\s*:EVENT:(\d+)\s.*?d0:0x([0-9a-fA-F]+)\s+d1:0x([0-9a-fA-F]+)")
CPS = re.compile(r"TRACE_CYCLES_PER_SEC::\s*(\d+)")
RUN, ZONE = 1, 1 << 1


def pct(v, p):
    v = sorted(v)
    return round(v[min(len(v) - 1, int(round(p / 100 * (len(v) - 1))))], 3) if v else None


def stats(v):
    return {"n": len(v), "min": round(min(v), 3) if v else None, "median": pct(v, 50),
            "p95": pct(v, 95), "p99": pct(v, 99), "max": round(max(v), 3) if v else None}


def main():
    path = sys.argv[1]
    cps, ev = None, []
    for line in open(path, errors="replace"):
        m = CPS.search(line)
        if m:
            cps = int(m.group(1))
            continue
        m = LINE.match(line)
        if m:
            ev.append((int(m.group(1), 16), int(m.group(3)), int(m.group(4), 16), int(m.group(5), 16)))
    ev.sort()
    ms = lambda c: c * 1000.0 / cps
    frames, last31 = {}, {}
    for t, e, d0, d1 in ev:
        if e == 30:
            frames[d0] = (t, d1)
    stops, state = [], None
    last1 = last31 = None
    inf, ipc = [], []
    pending31 = None
    last2 = None
    for i, (t, e, d0, d1) in enumerate(ev):
        if e == 31:
            last31 = (t, d0, d1)
            pending31 = last31
            if d0 in frames:
                inf.append(ms(t - frames[d0][0]))
        elif e == 1:
            last1 = (t, d0, d1)
            if pending31:
                ipc.append(ms(t - pending31[0]))
                pending31 = None
        elif e == 2:
            last2 = (t, d0, d1)
        elif e == 3:
            prev, state = state, d0
            if prev == RUN and d0 != RUN and d1 & ZONE and last1 and last31:
                f = frames.get(last31[1])
                line_t = last2[0] if last2 and last2[0] >= last1[0] else t
                # gpiosim (priority 60) handles the coil write inside estopd's
                # MsgSend, so its event 20 comes before estopd's event 2
                relay = next((tt for tt, ee, _, _ in ev if ee == 20 and last1[0] <= tt <= t), None)
                rec = {"frame": last31[1], "flags": last31[2],
                       "camera_to_hand": f[1] / 1000.0 if f else None,
                       "inference": ms(last31[0] - f[0]) if f else None,
                       "ipc": ms(last1[0] - last31[0]),
                       "driver": ms(line_t - last1[0]),
                       "to_relays": ms(relay - last1[0]) if relay else None}
                rec["camera_to_line"] = (rec["camera_to_hand"] + rec["inference"] + rec["ipc"] + rec["driver"]) if f else None
                stops.append({k: (round(v, 3) if isinstance(v, float) else v) for k, v in rec.items()})
    out = {"trace": path, "cycles_per_sec": cps, "events": len(ev),
           "frames_in_hand": len(frames), "zone_stops": len(stops), "stops": stops,
           "per_stop": {k: stats([s[k] for s in stops if s[k] is not None])
                        for k in ("camera_to_hand", "inference", "ipc", "driver", "to_relays", "camera_to_line")},
           "all_frames": {"inference": stats(inf), "decision_to_permit": stats(ipc)}}
    for s in stops:
        print(f"frame {s['frame']}: camera->hand {s['camera_to_hand']} ms, inference {s['inference']}, "
              f"ipc {s['ipc']}, driver {s['driver']}, permit->relays {s['to_relays']}, camera->line {s['camera_to_line']}")
    for k, v in out["per_stop"].items():
        print(f"{k:15s} {v}")
    for k, v in out["all_frames"].items():
        print(f"all frames {k:20s} {v}")
    if "--json" in sys.argv:
        json.dump(out, open(sys.argv[sys.argv.index("--json") + 1], "w"), indent=1)


if __name__ == "__main__":
    main()
