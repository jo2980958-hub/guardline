#!/usr/bin/env python3
"""The target side must hang together (review item H2).

- Every source in target/install.manifest exists (repo files) or is produced
  by this build (build: entries).
- Every zonewatch and estopd command line in target/*.sh and target/*.xml uses
  only options those programs accept, and every /usr/share or /data path they
  name is installed by the manifest.
- The sensor config's file_camera address is installed by the manifest.
- tools/make-qemu-clip.sh produces uncompressed ARGB QuickTime ("raw ").
"""
import glob, json, os, re, shlex, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ok = True
def check(cond, msg):
    global ok
    print(("ok   " if cond else "FAIL ") + msg)
    ok &= bool(cond)

def src(p):
    return open(os.path.join(ROOT, p)).read()

manifest = {}
for line in src("target/install.manifest").splitlines():
    if line.strip() and not line.startswith("#"):
        d, s = line.split("=", 1)
        manifest[d] = s
BUILD_OUTPUTS = {"estopd", "gpiosim", "sensorwatch", "estopctl", "zonewatch", "guardpanel", "guardline.mov"}
for d, s in manifest.items():
    if s.startswith("models/"):
        check(s in src("tools/fetch-deps.sh"), f"manifest {d} <- {s} fetched by tools/fetch-deps.sh")
    elif s.startswith("build:"):
        check(s[6:] in BUILD_OUTPUTS, f"manifest {d} <- known build output {s}")
    else:
        check(os.path.exists(os.path.join(ROOT, s)), f"manifest {d} <- {s} exists")
cm = src("CMakeLists.txt")
for t in ("estopd", "gpiosim", "estopctl", "zonewatch", "guardpanel"):
    check(re.search(r"add_executable\(%s\b" % t, cm), f"CMake builds {t}")
check("guardline.mov" in src("tools/make-qemu-clip.sh"), "make-qemu-clip.sh makes guardline.mov")

zw_flags = set(re.findall(r'a == "(--[a-z-]+)"', src("vision/zonewatch.cpp")))
estopd_opts = re.search(r'getopt\(argc, argv, "([^"]+)"\)', src("driver/qnx/estopd.c")).group(1)
estopd_flags = {"-" + c for c in estopd_opts if c != ":"}

def commands():
    for f in sorted(glob.glob(os.path.join(ROOT, "target", "*.sh"))):
        for line in open(f):
            line = line.split("#", 1)[0]
            for prog in ("zonewatch", "estopd"):
                m = re.search(r"(?:^|\s|/)%s\s+(.*?)(?:&|$)" % prog, line)
                if m:
                    yield os.path.basename(f), prog, shlex.split(m.group(1))
    for f in sorted(glob.glob(os.path.join(ROOT, "target", "*.xml"))):
        x = open(f).read()
        for comp in re.findall(r"<SLM:component.*?</SLM:component>", x, re.S):
            cmd = re.search(r"<SLM:command>([^<]+)</SLM:command>", comp).group(1)
            prog = os.path.basename(cmd)
            args = re.search(r"<SLM:args>([^<]*)</SLM:args>", comp)
            argv = shlex.split(args.group(1) if args else "")
            if prog == "on":  # on [-A spec] [-u user] [-p prio] /usr/bin/prog args...
                i = next((k for k, a in enumerate(argv) if a.startswith("/usr/bin/")), None)
                check(i is not None, f"{os.path.basename(f)}: on runs a program from /usr/bin")
                if i is None:
                    continue
                cmd, prog, argv = argv[i], os.path.basename(argv[i]), argv[i + 1:]
            if prog in ("zonewatch", "estopd"):
                yield os.path.basename(f), prog, argv
            if cmd.startswith("/usr/"):
                check(cmd in manifest, f"{os.path.basename(f)}: {cmd} is installed")

seen = 0
for where, prog, args in commands():
    seen += 1
    allowed = zw_flags if prog == "zonewatch" else estopd_flags
    flags = [a for a in args if a.startswith("-")]
    bad = [a for a in flags if a not in allowed]
    check(not bad, f"{where}: {prog} {' '.join(args)}" + (f"  (unknown: {bad})" if bad else ""))
    for a in args:
        if a.startswith("/usr/share") or a.startswith("/data/"):
            check(a in manifest, f"{where}: {a} is installed")
    if prog == "zonewatch":
        check(("--camera" in args) != ("--video" in args), f"{where}: zonewatch has exactly one source")
check(seen >= 4, f"found {seen} zonewatch/estopd command lines")
for doc in ("README.md",):
    for path in set(re.findall(r"/usr/share/guardline/[\w./-]+", src(doc))):
        if not path.endswith("/"):
            check(path in manifest, f"{doc} names {path}: installed")

conf = src("target/sensor-qemu.conf")
addr = re.findall(r"address\s*=\s*(\S+)", conf)
check(addr and all(a in manifest for a in addr), f"sensor-qemu.conf file_camera address installed: {addr}")
for z in ("data/courtyard-zone.json", "target/zones/cell-pi5.json"):
    d = json.load(open(os.path.join(ROOT, z)))
    check(len(d["reference_size"]) == 2 and len(d["danger"]) >= 3, f"{z} is a valid zone")

out = os.path.join(tempfile.mkdtemp(prefix="gl-clip-"), "guardline.mov")   # $TMPDIR, else /tmp
r = subprocess.run([os.path.join(ROOT, "tools", "make-qemu-clip.sh"), out], cwd=ROOT,
                   env=dict(os.environ, CLIP_SECONDS="1"), capture_output=True, text=True)
check(r.returncode == 0, "make-qemu-clip.sh runs")
p = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                    "stream=codec_name,codec_tag_string,pix_fmt,width,height", "-of", "json", out],
                   capture_output=True, text=True)
st = json.loads(p.stdout)["streams"][0] if p.returncode == 0 else {}
check(st.get("codec_name") == "rawvideo" and st.get("pix_fmt") == "argb" and st.get("codec_tag_string") == "raw ",
      f"clip is rawvideo/argb/'raw ' like the image's sample: {st}")
os.remove(out)
sys.exit(0 if ok else 1)
