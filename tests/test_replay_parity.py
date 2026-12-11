#!/usr/bin/env python3
"""replay_parity aligns on the clip frame: a run that skipped camera frames
(a loaded target) must not show up as disagreements. Uses the recorded host
and QNX logs of the courtyard clip and drops frames from the QNX one the way
a starved camera does (runs of 1 to 3, 38 in all)."""
import json, os, random, sys
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, "..", "tools"))
import replay_parity as cr

d = os.path.join(here, "..", "logs", "qemu")
host = cr.load(os.path.join(d, "replay-1", "host-zonewatch.jsonl"))
qnx = cr.load(os.path.join(d, "replay-2", "zonewatch.jsonl"))
rnd = random.Random(7)
drop = set()
while len(drop) < 38:
    s = rnd.randrange(5, 395)
    drop.update(range(s, s + rnd.randint(1, 3)))
drop = set(sorted(drop)[:38])
skipped = [r for r in qnx if r["frame"] not in drop]
for i, r in enumerate(skipped):  # zonewatch numbers the frames it analysed
    r["frame"] = i

clip = cr.agree(host, skipped, "clip")
assert clip["skipped_in_second"] == 38, clip["skipped_in_second"]
assert clip["common_frames"] == 362 and clip["occupied_agree"] == 362, clip
assert clip["people_count_agree"] == 362
counter = cr.agree(host, skipped, "counter")
assert counter["occupied_agree"] < 362  # the old matching calls the shift a disagreement
print(f"clip-aligned 362/362 with 38 skipped; counter-aligned {counter['occupied_agree']}/362")

# A run that starts one (or two) clip frames late, as one loaded QNX run did, plus a duplicate
# final stamp: the offset search must find the shift and the duplicate must not count as a skip.
for late in (1, 2):
    shifted = [dict(r) for r in qnx[late:]]
    for i, r in enumerate(shifted):
        r["frame"] = i
    dup = dict(shifted[-1]); dup["t_ns"] += 1_900_000; dup["frame"] += 1
    shifted.append(dup)
    g = cr.agree(host, shifted, "clip")
    assert g["start_offset"] == late, g["start_offset"]
    assert g["common_frames"] == 400 - late and g["occupied_agree"] == 400 - late, g
    assert g["people_count_agree"] == 400 - late and g["skipped_in_second"] == late, g
    nosearch = cr.agree(host, shifted, "clip", window=0)
    assert nosearch["occupied_agree"] < g["occupied_agree"]
print("start offset +1 and +2 found; 399/399 and 398/398 after the shift; final duplicate dropped")
