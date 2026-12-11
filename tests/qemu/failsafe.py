#!/usr/bin/env python3
"""Fail-safe trials on the QNX target (run as root with the target's python3).

    python3 failsafe.py OUT.jsonl [trials per fault] [faults...]

Faults, each injected while the machine is in RUN with zonewatch watching the
courtyard clip through camapi (camera unit 2):

  camera-stall   SIGSTOP the Sensor Framework service: frames stop arriving
  vision-hang    SIGSTOP zonewatch: permits stop, the process stays alive
  vision-crash   SIGKILL zonewatch: the kernel closes its /dev/estop descriptor
  driver-kill    SIGKILL estopd: nobody toggles the watchdog line any more

For each trial: the CLOCK_MONOTONIC time just before the signal, the time
gpiosim saw the relays drop (/dev/gpio/plant changed_ns, same clock), why
they dropped (coil line written LOW, or the watchdog monostable expired), and
the first-out cause estopd reports. Needs gpiosim running; starts estopd,
the sensor service and zonewatch itself.

GL_SLM=1: guardline runs under its SLM instance (the security-policy image,
tools/qemu/target/secpol-start.sh). Nothing is started here: each trial waits
for SLM's zonewatch and estopd, records their security types, injects, and
leaves the restart to SLM (a stalled zonewatch or camera is then killed so SLM
starts a fresh one).
"""
import json, os, signal, subprocess, sys, time

G = "/usr/share/guardline"
DEVNULL = subprocess.DEVNULL


def sh(cmd):
    return subprocess.run(cmd, shell=True, capture_output=True, text=True).stdout


def pid_of(name):
    for line in sh(f"pidin -p {name} -f a").split():
        if line.isdigit():
            return int(line)
    return None


def read(path):
    try:
        with open(path) as f:
            return f.read()
    except OSError:
        return ""


def plant():
    d = {}
    for line in read("/dev/gpio/plant").splitlines():
        k, _, v = line.partition(" ")
        d[k] = v
    return d


def estop_field(text, key):
    for line in text.splitlines():
        if line.startswith(key):
            return line[len(key):].strip()
    return ""


def wait(cond, timeout):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if cond():
            return True
        time.sleep(0.005)
    return False


def start_bg(argv, log):
    return subprocess.Popen(argv, stdin=DEVNULL, stdout=open(log, "a"), stderr=subprocess.STDOUT,
                            start_new_session=True)


def ensure_estopd():
    if os.path.exists("/dev/estop") and pid_of("estopd"):
        return
    # GL_ESTOPD / GL_ESTOPD_ARGS: tests/qemu/ablation.sh runs a comparison build here
    argv = [os.environ.get("GL_ESTOPD", "estopd")] + os.environ.get("GL_ESTOPD_ARGS", "-o -v").split()
    start_bg(argv, "/tmp/estopd.log")
    wait(lambda: os.path.exists("/dev/estop"), 5)


def restart_camera():
    sh("slay -f sensor")
    time.sleep(1)
    start_bg(["sensor", "-U", "521:521", "-r", "/data/share/sensor", "-c", f"{G}/sensor-qemu.conf"],
             "/dev/null")
    sh("waitfor /dev/sensor/camera2 10")


def start_zonewatch():
    sh("slay -f zonewatch")
    restart_camera()
    return start_bg(["zonewatch", "--camera", "2", "--zone", f"{G}/zones/courtyard-zone.json",
                     "--model", f"{G}/models/yolox_tiny.onnx", "--threads", "2", "--no-view"],
                    "/tmp/zw-failsafe.log")


def get_to_run(timeout=30):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if estop_field(read("/dev/estop"), "state").startswith("RUN"):
            # stay in RUN for half a second with the relays energised
            if wait(lambda: plant().get("relays") == "energised", 0.5):
                time.sleep(0.5)
                if estop_field(read("/dev/estop"), "state").startswith("RUN"):
                    return True
        if SLM:
            # under the policy only guardpanel_t holds guardline/reset; reset as the panel would
            sh("on -T guardpanel_t -u 1050:36 sh -c 'echo reset > /dev/estop'")
        else:
            try:
                with open("/dev/estop", "w") as f:
                    f.write("reset\n")
            except OSError:
                pass
        time.sleep(0.1)
    return False


SLM = os.environ.get("GL_SLM") == "1"
WATCH_S = float(os.environ.get("GL_WATCH_S", "3"))  # how long a trial watches for the relays to drop


def types():
    return " ".join(f"{l.split()[2].split('/')[-1]}:{l.split()[1]}" for l in sh("pidin -f a_n").splitlines()
                    if len(l.split()) >= 3 and l.split()[2].split("/")[-1] in ("estopd", "zonewatch", "gpiosim"))


def clear_vision_abandoned():
    """The trials' own vision losses (each hang/crash costs zonewatch a restart) reach
    estopd's restart cap (-L 5:60000) and latch vision-abandoned, which refuses reset.
    The documented operator reset is a driver restart: slay estopd, SLM brings it back."""
    if "vision-abandoned" not in estop_field(read("/dev/estop"), "active"):
        return False
    old = pid_of("estopd")
    sh("slay -f estopd")
    wait(lambda: pid_of("estopd") not in (None, old) and os.path.exists("/dev/estop")
         and "vision-abandoned" not in estop_field(read("/dev/estop"), "active"), 20)
    return True


def trial_slm(fault):
    time.sleep(float(os.environ.get("GL_SLM_GAP", "2")))
    up = lambda: os.path.exists("/dev/estop") and pid_of("estopd") and pid_of("zonewatch")
    # No relaunch: secpol-start.sh runs slm -R 120/min, so SLM itself must bring them back.
    if not wait(up, 30):
        return {"fault": fault, "error": "SLM components not up (SLM did not restart them)"}
    cleared = clear_vision_abandoned()
    if not get_to_run():
        return {"fault": fault, "error": "never reached RUN"}
    zw, estopd, sensor = pid_of("zonewatch"), pid_of("estopd"), pid_of("sensor")
    rec = {"fault": fault, "mode": "slm", "types": types(), "cap_cleared": cleared,
           "pids": [zw, estopd, sensor]}
    before = plant().get("changed_ns")
    target = {"camera-stall": (sensor, signal.SIGSTOP), "vision-hang": (zw, signal.SIGSTOP),
              "vision-crash": (zw, signal.SIGKILL), "driver-kill": (estopd, signal.SIGKILL)}[fault]
    t0 = time.monotonic_ns()
    os.kill(target[0], target[1])
    released = wait(lambda: plant().get("relays") == "released" and plant().get("changed_ns") != before, 3)
    p = plant()
    status = read("/dev/estop")
    rec.update({"inject_ns": t0, "released": released,
                "relays_dropped_ns": int(p.get("changed_ns", "0")), "off_reason": p.get("off_reason"),
                "first_out": estop_field(status, "first-out") if status else "(estopd gone)"})
    rec["inject_to_relays_ms"] = round((rec["relays_dropped_ns"] - t0) / 1e6, 3) if released else None
    if fault == "camera-stall":
        os.kill(sensor, signal.SIGCONT)
    if fault in ("camera-stall", "vision-hang"):
        os.kill(zw, signal.SIGKILL)
    # SLM restarts what died; wait for a new zonewatch (and estopd)
    wait(lambda: pid_of("zonewatch") not in (None, zw) and os.path.exists("/dev/estop")
         and pid_of("estopd") not in (None,) and (fault != "driver-kill" or pid_of("estopd") != estopd), 20)
    rec["after_restart"] = types()
    return rec


def trial(fault):
    if SLM:
        return trial_slm(fault)
    ensure_estopd()
    zw = start_zonewatch()
    if not get_to_run():
        zw.kill()
        return {"fault": fault, "error": "never reached RUN"}
    sensor = pid_of("sensor")
    estopd = pid_of("estopd")
    before = plant().get("changed_ns")
    target = {"camera-stall": (sensor, signal.SIGSTOP), "vision-hang": (zw.pid, signal.SIGSTOP),
              "vision-crash": (zw.pid, signal.SIGKILL), "driver-kill": (estopd, signal.SIGKILL)}[fault]
    t0 = time.monotonic_ns()
    os.kill(target[0], target[1])
    released = wait(lambda: plant().get("relays") == "released" and plant().get("changed_ns") != before, WATCH_S)
    p = plant()
    status = read("/dev/estop")
    rec = {"fault": fault, "watch_s": WATCH_S, "state_after": estop_field(status, "state") if status else "(estopd gone)", "inject_ns": t0, "released": released,
           "relays_dropped_ns": int(p.get("changed_ns", "0")), "off_reason": p.get("off_reason"),
           "first_out": estop_field(status, "first-out") if status else "(estopd gone)"}
    rec["inject_to_relays_ms"] = round((rec["relays_dropped_ns"] - t0) / 1e6, 3) if released else None
    # clean up
    if fault == "camera-stall":
        os.kill(sensor, signal.SIGCONT)
    if fault == "vision-hang":
        os.kill(zw.pid, signal.SIGKILL)
    if fault != "vision-crash":
        zw.kill()
    zw.wait()
    if fault == "driver-kill":
        wait(lambda: not os.path.exists("/dev/estop"), 2)
        ensure_estopd()
        rec["after_restart"] = estop_field(read("/dev/estop"), "state")
    return rec


def main():
    out = sys.argv[1]
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 5
    faults = sys.argv[3:] or ["camera-stall", "vision-hang", "vision-crash", "driver-kill"]
    with open(out, "a") as f:
        for fault in faults:
            for i in range(n):
                rec = trial(fault)
                rec["trial"] = i
                f.write(json.dumps(rec) + "\n")
                f.flush()
                print(json.dumps(rec), flush=True)
    if not SLM:
        sh("slay -f zonewatch")


if __name__ == "__main__":
    main()
