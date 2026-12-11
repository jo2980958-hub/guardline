#!/usr/bin/env python3
"""Dual-channel e-stop on the QNX target, through estopd (run as root, GL_SLM=1).

    GL_SLM=1 python3 estop_channels.py OUT.jsonl [trials]

The e-stop has two contacts wired antivalent: channel A (pin 5) reads LOW when
healthy, channel B (pin 6) reads HIGH. A real press flips both. One channel
alone means a broken or welded contact. For each case the machine is first
brought to RUN, then gpiosim's input pins are set the way the wiring would
read, and we record the time from the pin write to the relays dropping
(gpiosim's /dev/gpio/plant, same CLOCK_MONOTONIC), the first-out cause, and
whether a fault (needs acknowledgement) is latched 300 ms later. A one-channel
fault must survive the channel closing again and clear only after a full
press and release with both channels following.
"""
import json, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ.setdefault("GL_SLM", "1")
from failsafe import plant, read, estop_field, wait, get_to_run, sh  # noqa: E402

A, B = 5, 6
HEALTHY = {A: "0", B: "1"}
CASES = {"press-both": {A: "1", B: "0"}, "channel-a-only": {A: "1"}, "channel-b-only": {B: "0"}}


def setpins(levels):
    for pin, v in levels.items():
        with open(f"/dev/gpio/{pin}", "w") as f:
            f.write(v + "\n")


def panel(cmd):
    sh(f"on -T guardpanel_t -u 1050:36 sh -c 'echo {cmd} > /dev/estop'")


def trial(case, n):
    setpins(HEALTHY)
    panel("ack")
    if not get_to_run():
        return {"case": case, "trial": n, "error": "never reached RUN"}
    before = plant().get("changed_ns")
    t0 = time.monotonic_ns()
    setpins(CASES[case])
    released = wait(lambda: plant().get("relays") == "released" and plant().get("changed_ns") != before, 3)
    p = plant()
    time.sleep(0.3)
    st = read("/dev/estop")
    rec = {"case": case, "trial": n, "released": released, "off_reason": p.get("off_reason"),
           "pin_to_relays_ms": round((int(p.get("changed_ns", "0")) - t0) / 1e6, 3) if released else None,
           "state_after_300ms": estop_field(st, "state"), "first_out": estop_field(st, "first-out"),
           "active": estop_field(st, "active")}
    panel("reset")
    time.sleep(0.2)
    rec["reset_while_pressed"] = estop_field(read("/dev/estop"), "state")
    setpins(HEALTHY)
    time.sleep(0.2)
    panel("ack")
    rec["after_release_ack"] = estop_field(read("/dev/estop"), "state")
    # a discrepancy fault clears only after both channels open together and
    # close together: press and release the button properly
    setpins(CASES["press-both"])
    time.sleep(0.2)
    setpins(HEALTHY)
    time.sleep(0.2)
    panel("ack")
    rec["after_full_cycle_ack"] = estop_field(read("/dev/estop"), "state")
    return rec


def main():
    out, trials = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 3
    with open(out, "a") as f:
        for n in range(trials):
            for case in CASES:
                rec = trial(case, n)
                print(json.dumps(rec), flush=True)
                f.write(json.dumps(rec) + "\n")


if __name__ == "__main__":
    main()
