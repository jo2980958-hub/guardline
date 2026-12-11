#!/usr/bin/env python3
"""SLM supervision on the QNX target (as root, after target/start-qemu.sh).

    python3 slm_restart.py OUT.jsonl [rounds]

Each round SIGKILLs one guardline process and times, on CLOCK_MONOTONIC, how
long SLM takes to have it running again, and what the driver says afterwards:
  estopd     /dev/estop is back, state, and the vision channel claimed again
  zonewatch  a new zonewatch pid holds the vision channel
  guardpanel a new guardpanel pid is running
"""
import json, os, signal, subprocess, sys, time


def pids(name):
    out = subprocess.run(["pidin", "-p", name, "-f", "a"], capture_output=True, text=True).stdout
    return {int(x) for x in out.split() if x.isdigit()}


def read(p):
    try:
        return open(p).read()
    except OSError:
        return ""


def field(text, key):
    for line in text.splitlines():
        if line.startswith(key):
            return line[len(key):].strip()
    return ""


def wait(cond, timeout):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        v = cond()
        if v:
            return v
        time.sleep(0.01)
    return None


def round_for(name):
    old = pids(name)
    if not old:
        return {"process": name, "error": "not running"}
    t0 = time.monotonic_ns()
    for p in old:
        os.kill(p, signal.SIGKILL)
    rec = {"process": name, "killed": sorted(old)}
    new = wait(lambda: pids(name) - old or None, 20)
    rec["restarted_ms"] = round((time.monotonic_ns() - t0) / 1e6, 1) if new else None
    if name == "estopd":
        wait(lambda: os.path.exists("/dev/estop") and read("/dev/estop"), 10)
        rec["state_after_restart"] = field(read("/dev/estop"), "state")
    if name in ("estopd", "zonewatch"):
        claimed = wait(lambda: "zonewatch pid" in field(read("/dev/estop"), "vision")
                       and (name != "zonewatch" or str(min(pids("zonewatch") or {0})) in read("/dev/estop")), 30)
        rec["vision_claimed_ms"] = round((time.monotonic_ns() - t0) / 1e6, 1) if claimed else None
        rec["first_out"] = field(read("/dev/estop"), "first-out")
    return rec


def main():
    out, rounds = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 3
    with open(out, "a") as f:
        for i in range(rounds):
            for name in ("zonewatch", "estopd", "guardpanel"):
                rec = round_for(name)
                rec["round"] = i
                f.write(json.dumps(rec) + "\n")
                f.flush()
                print(json.dumps(rec), flush=True)
                time.sleep(3)


if __name__ == "__main__":
    main()
