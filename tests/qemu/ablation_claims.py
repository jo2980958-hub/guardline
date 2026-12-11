#!/usr/bin/env python3
"""Per-claim checks for tests/qemu/ablation_claims.sh, on the boot-policy image, as root,
with guardline running under SLM (tests/qemu/ablate-slm.sh picks the estopd binary).

    python3 ablation_claims.py reset OUT.jsonl TRIALS DESIGN
    python3 ablation_claims.py latch OUT.jsonl TRIALS DESIGN

reset  Who may restart the machine. Each trial: RUN, the e-stop is pressed and released
       (gpiosim's input pins, both channels), then one identity writes "reset" to
       /dev/estop (estopctl reset, the same check as the panel's devctl) once estopd reports
       the reset ready; we record whether the relays are energised 1 s later. Identities:
       zonewatch_t uid 1050 (the vision process: it may permit, never reset), root of the
       image (type qsti_t, an operator's login), guardpanel_t uid 1050 (the panel, allowed).
latch  Dual-channel e-stop. Each trial: RUN, one channel opens alone for 300 ms and
       closes again (the other channel never moved: a welded contact), then the panel
       acknowledges and resets; we record the state and whether the relays are energised.
Every record gets "design" (the estopd under test).
"""
import json, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ["GL_SLM"] = "1"
from failsafe import plant, read, estop_field, wait, get_to_run, sh  # noqa: E402

A, B = 5, 6
HEALTHY = {A: "0", B: "1"}
PRESSED = {A: "1", B: "0"}
WHO = {
    "zonewatch_t uid 1050": "on -T zonewatch_t -u 1050:521 sh -c '{c}'",
    "root (qsti_t)": "sh -c '{c}'",
    "guardpanel_t uid 1050": "on -T guardpanel_t -u 1050:36 sh -c '{c}'",
}


def setpins(levels):
    for pin, v in levels.items():
        with open(f"/dev/gpio/{pin}", "w") as f:
            f.write(v + "\n")


def as_(who, cmd):
    r = sh(WHO[who].format(c="exec 2>&1; " + cmd + "; echo rc=$?"))
    return r.strip().replace("\n", " ")


def ready(timeout=6):
    """wait until estopd says a reset would be accepted on the merits (three clear frames,
    nothing active); the clip's pedestrian otherwise blocks some resets"""
    return wait(lambda: estop_field(read("/dev/estop"), "reset").startswith("ready"), timeout)


def energised_after(s):
    time.sleep(s)
    return plant().get("relays") == "energised"


def clear():
    setpins(HEALTHY)
    time.sleep(0.2)
    as_("guardpanel_t uid 1050", "echo ack > /dev/estop")
    # a discrepancy fault needs a full press and release before ack clears it
    setpins(PRESSED); time.sleep(0.2); setpins(HEALTHY); time.sleep(0.2)
    as_("guardpanel_t uid 1050", "echo ack > /dev/estop")


def reset_trial(who, n, design):
    clear()
    if not get_to_run():
        return {"design": design, "test": "reset", "who": who, "trial": n, "error": "never reached RUN"}
    setpins(PRESSED)
    stopped = wait(lambda: plant().get("relays") == "released", 2)
    time.sleep(0.3)
    setpins(HEALTHY)
    was_ready = ready()
    before = estop_field(read("/dev/estop"), "state")
    out = as_(who, "estopctl reset")
    right_after = estop_field(read("/dev/estop"), "state")
    on = energised_after(1.0)
    rec = {"design": design, "test": "reset", "who": who, "trial": n, "estop_stopped": stopped,
           "reset_ready": was_ready, "state_before": before, "write": out, "state_right_after": right_after, "state_after": estop_field(read("/dev/estop"), "state"),
           "relays_energised_after_1s": on}
    as_("guardpanel_t uid 1050", "echo stop > /dev/estop")
    return rec


def latch_trial(chan, n, design):
    clear()
    if not get_to_run():
        return {"design": design, "test": "latch", "channel": chan, "trial": n, "error": "never reached RUN"}
    setpins({A: "1"} if chan == "A" else {B: "0"})
    released = wait(lambda: plant().get("relays") == "released", 2)
    time.sleep(0.3)
    fault = estop_field(read("/dev/estop"), "state")
    setpins(HEALTHY)  # the channel closes again; the other one never moved
    time.sleep(0.3)
    ack = as_("guardpanel_t uid 1050", "estopctl ack")
    was_ready = ready()
    rst = as_("guardpanel_t uid 1050", "estopctl reset")
    right_after = estop_field(read("/dev/estop"), "state")
    on = energised_after(1.0)
    rec = {"design": design, "test": "latch", "channel": chan, "trial": n, "released": released,
           "state_after_300ms": fault, "ack": ack, "reset_ready": was_ready, "reset": rst, "state_right_after_reset": right_after,
           "state_after": estop_field(read("/dev/estop"), "state"),
           "active": estop_field(read("/dev/estop"), "active"), "relays_energised_after_1s": on}
    as_("guardpanel_t uid 1050", "echo stop > /dev/estop")
    return rec


def main():
    test, out, trials, design = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
    with open(out, "a") as f:
        for n in range(trials):
            cases = list(WHO) if test == "reset" else ["A", "B"]
            for c in cases:
                rec = reset_trial(c, n, design) if test == "reset" else latch_trial(c, n, design)
                print(json.dumps(rec), flush=True)
                f.write(json.dumps(rec) + "\n")
    clear()


if __name__ == "__main__":
    main()
