#!/usr/bin/env python3
"""Panel checks (review items M5, L7): render the panel headless against a
live host driver and look at the pixels.
- The STOP button contains no hazard yellow: it is an operator stop, and
  red-on-yellow is reserved for emergency-stop devices.
- No keyboard hints are drawn on the operator buttons."""
import os, struct, subprocess, sys, tempfile, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
B = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build")
run = tempfile.mkdtemp(prefix="gl-panel-")   # $TMPDIR, else /tmp
env = dict(os.environ, GUARDLINE_RUN=run, GL_FONT_DIR=os.path.join(ROOT, "panel", "fonts"))
procs = []
ok = True
def check(cond, msg):
    global ok
    print(("ok   " if cond else "FAIL ") + msg)
    ok &= bool(cond)

def bmp_pixels(path):
    d = open(path, "rb").read()
    off, = struct.unpack_from("<I", d, 10)
    w, h = struct.unpack_from("<ii", d, 18)
    bpp, = struct.unpack_from("<H", d, 28)
    rowlen = (w * bpp // 8 + 3) & ~3
    def px(x, y):
        yy = (h - 1 - y) if h > 0 else y
        i = off + yy * rowlen + x * (bpp // 8)
        b, g, r = d[i], d[i + 1], d[i + 2]
        return r, g, b
    return abs(w), abs(h), px

try:
    p = subprocess.Popen([os.path.join(B, "plantsim")], env=env, stdout=subprocess.DEVNULL)
    procs.append(p)
    for _ in range(100):
        if os.path.exists(os.path.join(run, "gpio.bank")):
            break
        time.sleep(0.02)
    e = subprocess.Popen([os.path.join(B, "estopd_host")], env=env, stdout=subprocess.PIPE)
    procs.append(e)
    e.stdout.readline()
    shot = os.path.join(run, "panel.bmp")
    r = subprocess.run([os.path.join(B, "guardpanel"), "--shot", shot, "--after", "300"], env=env,
                       capture_output=True, text=True, timeout=30)
    check(r.returncode == 0 and os.path.exists(shot), "panel renders headless")
    w, h, px = bmp_pixels(shot)
    check((w, h) == (1280, 720), f"1280x720 ({w}x{h})")
    yellow = 0
    red = 0
    for y in range(560, 672):
        for x in range(1060, 1256):
            r_, g_, b_ = px(x, y)
            if r_ > 200 and 150 < g_ < 220 and b_ < 60:
                yellow += 1
            if r_ > 170 and g_ < 70 and b_ < 60:
                red += 1
    check(yellow == 0, f"STOP button has no hazard yellow ({yellow} px)")
    check(red > 15000, f"STOP button is plain red ({red} px)")
finally:
    for p in procs:
        p.kill()
        p.wait()
srcs = open(os.path.join(ROOT, "panel", "guardpanel.c")).read()
check('"key R"' not in srcs and '"key A"' not in srcs, "no keyboard hints on the operator buttons")
sys.exit(0 if ok else 1)
