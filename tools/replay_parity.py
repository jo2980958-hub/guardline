#!/usr/bin/env python3
"""Compare zonewatch replay logs of the same clip (for example host vs QNX).

    tools/replay_parity.py NAME=zonewatch.jsonl [NAME=zonewatch.jsonl ...] [--json OUT]

For each log: frames, frames occupied, zone entries while the driver said RUN,
stops (RUN -> not RUN), returns to RUN, and violations (a frame with a person in
the zone answered with RUN). For the first log against each other one, frame by
frame: how often "occupied" and the person count agree, and
which frames start an occupied stretch in one log but not the other.

Frames are matched on the clip frame, not on the analysed-frame counter: the
clip frame is (t_ns - first t_ns) / period, from the camera's capture stamps,
with the period from --fps (default 10, the clip's rate). A loaded target
that skips camera frames then compares frame N of the clip with frame N of
the clip, and the skipped ones are counted as "skipped", not as
disagreements. --align counter restores the old analysed-frame matching.

A frame lost before the first delivered one shifts the whole clip index of
that log. So the second log's index is tried at offsets -3..+3 (--offset-window
N) and the offset with the most "occupied" agreements is used (ties: the
smallest |offset|); it is reported as start_offset. A final stamp less than
half a period after the previous one (a duplicate delivery) is dropped.
"""
import json, sys

RUN = 1

def load(path):
    rows = []
    for line in open(path):
        line = line.strip()
        if line:
            rows.append(json.loads(line))
    return rows

def summary(rows):
    pairs = list(zip(rows, rows[1:]))
    entries = [c["frame"] for p, c in pairs if c["occupied"] and not p["occupied"] and p["state"] == RUN]
    return {
        "frames": len(rows),
        "frames_occupied": sum(r["occupied"] for r in rows),
        "entries_while_running": len(entries),
        "entry_frames": entries,
        "stops": sum(1 for p, c in pairs if p["state"] == RUN and c["state"] != RUN),
        "returns_to_run": sum(1 for p, c in pairs if p["state"] != RUN and c["state"] == RUN),
        "violations": [r["frame"] for r in rows if r["occupied"] and r["state"] == RUN],
        "occupied_onsets": [c["frame"] for p, c in pairs if c["occupied"] and not p["occupied"]],
        "infer_ms_median": sorted(r["infer_ms"] for r in rows)[len(rows) // 2] if rows else None,
    }

def clip_index(rows, fps):
    """{clip frame: row}, from capture stamps; the first row seen for a slot wins."""
    if not rows:
        return {}
    t0, period = rows[0]["t_ns"], 1e9 / fps
    if len(rows) > 1 and rows[-1]["t_ns"] - rows[-2]["t_ns"] < period / 2:
        rows = rows[:-1]
    out = {}
    for r in rows:
        out.setdefault(int(round((r["t_ns"] - t0) / period)), r)
    return out

def best_offset(ia, ib, window):
    """Offset k (ib slot s -> clip frame s + k) with the most occupied agreements."""
    def score(k):
        return sum(ia[s + k]["occupied"] == r["occupied"] for s, r in ib.items() if s + k in ia)
    return max(range(-window, window + 1), key=lambda k: (score(k), -abs(k)))

def agree(a, b, align="clip", fps=10.0, window=3):
    offset = 0
    if align == "clip":
        ia, ib = clip_index(a, fps), clip_index(b, fps)
        if window:
            offset = best_offset(ia, ib, window)
            ib = {s + offset: r for s, r in ib.items()}
    else:
        ia = {r["frame"]: r for r in a}
        ib = {r["frame"]: r for r in b}
    common = sorted(set(ia) & set(ib))
    occ = sum(ia[f]["occupied"] == ib[f]["occupied"] for f in common)
    ppl = sum(ia[f]["people"] == ib[f]["people"] for f in common)
    inz = sum(ia[f]["in_zone"] == ib[f]["in_zone"] for f in common)
    diff = [f for f in common if ia[f]["occupied"] != ib[f]["occupied"]]
    return {"align": align, "start_offset": offset, "skipped_in_second": len(set(ia) - set(ib)),
            "common_frames": len(common), "occupied_agree": occ, "in_zone_agree": inz,
            "people_count_agree": ppl, "occupied_differs_at": diff}

def main(argv):
    out = None
    if "--json" in argv:
        i = argv.index("--json")
        out = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    align, fps, window = "clip", 10.0, 3
    if "--offset-window" in argv:
        i = argv.index("--offset-window")
        window = int(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    if not argv or "-h" in argv or "--help" in argv:
        print(__doc__ or "usage: replay_parity.py name=log.jsonl name=log.jsonl [--align clip|row] [--fps N]")
        return
    if "--align" in argv:
        i = argv.index("--align")
        align = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    if "--fps" in argv:
        i = argv.index("--fps")
        fps = float(argv[i + 1])
        argv = argv[:i] + argv[i + 2:]
    logs = []
    for a in argv:
        name, _, path = a.partition("=")
        logs.append((name, load(path)))
    res = {"runs": {n: summary(r) for n, r in logs}, "agreement": {}}
    for n, r in logs[1:]:
        res["agreement"][f"{logs[0][0]} vs {n}"] = agree(logs[0][1], r, align, fps, window)
    for n, s in res["runs"].items():
        print(f"{n}: frames {s['frames']}, occupied {s['frames_occupied']}, entries while running "
              f"{s['entries_while_running']} at {s['entry_frames']}, stops {s['stops']}, back to RUN "
              f"{s['returns_to_run']}, violations {len(s['violations'])}, inference median "
              f"{s['infer_ms_median']} ms")
    for k, g in res["agreement"].items():
        print(f"{k} ({g['align']}-aligned, start offset {g['start_offset']:+d}): {g['common_frames']} frames in both, "
              f"{g['skipped_in_second']} skipped by the second; occupied agrees on {g['occupied_agree']}, in-zone count "
              f"on {g['in_zone_agree']}, person count on {g['people_count_agree']}; occupied differs at "
              f"{g['occupied_differs_at']}")
    if out:
        json.dump(res, open(out, "w"), indent=1)

if __name__ == "__main__":
    main(sys.argv[1:])
