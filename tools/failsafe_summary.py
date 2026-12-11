#!/usr/bin/env python3
"""Summarise tests/qemu/failsafe.py output: per fault, how many trials released the
relays, why, the first-out cause, and fault -> relays-released times.

    tools/failsafe_summary.py logs/qemu/failsafe/failsafe.jsonl [--json OUT]
"""
import json, sys
from collections import Counter, defaultdict


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(round(p / 100 * (len(v) - 1))))]


rows = [json.loads(l) for l in open(sys.argv[1]) if l.strip()]
by = defaultdict(list)
for r in rows:
    by[r["fault"]].append(r)
out = {}
for fault, rs in by.items():
    t = [r["inject_to_relays_ms"] for r in rs if r.get("released")]
    s = {"trials": len(rs), "released": sum(1 for r in rs if r.get("released")),
         "off_reason": dict(Counter(r.get("off_reason") for r in rs)),
         "first_out": dict(Counter(r.get("first_out") for r in rs)),
         "errors": [r["error"] for r in rs if "error" in r]}
    if t:
        s.update(min_ms=min(t), median_ms=pct(t, 50), p95_ms=pct(t, 95), max_ms=max(t))
    if any("after_restart" in r for r in rs):
        s["after_restart"] = dict(Counter(r.get("after_restart") for r in rs))
    out[fault] = s
    print(f"{fault}: {s['released']}/{s['trials']} released; reason {s['off_reason']}; "
          f"first-out {s['first_out']}; ms min/median/p95/max "
          f"{s.get('min_ms')}/{s.get('median_ms')}/{s.get('p95_ms')}/{s.get('max_ms')}"
          + (f"; after restart {s['after_restart']}" if "after_restart" in s else ""))
if "--json" in sys.argv:
    json.dump(out, open(sys.argv[sys.argv.index("--json") + 1], "w"), indent=1)
