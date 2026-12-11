#!/usr/bin/env python3
"""Static checks of the QNX layer that can run without the SDK (review items
H1, M1, M2). They check that the policy, the launcher configs and the code
agree with each other, and that start-up happens in the documented order.
They do not replace compiling and running on QNX (TODO(SDK))."""
import glob, os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ok = True
def check(cond, msg):
    global ok
    print(("ok   " if cond else "FAIL ") + msg)
    ok &= bool(cond)
def src(p):
    return open(os.path.join(ROOT, p)).read()
def nocomment(s):
    return re.sub(r"#[^\n]*", "", s)

pol = nocomment(src("target/secpol/guardline.secpol"))
stubs = nocomment(src("target/secpol/image-types.secpol"))
declared = set(re.findall(r"\btype\s+(\w+)", pol + stubs))
attributes = set(re.findall(r"\battribute\s+(\w+)", pol))

def ability_block(t):
    m = re.search(r"allow\s+%s\s+self\s*:\s*ability\s*\{([^}]*)\}" % t, pol)
    return m.group(1).split() if m else []

# every name used in a rule is declared
used = set()
for m in re.finditer(r"allow\s+(\{[^}]*\}|\w+)\s+(\{[^}]*\}|\w+)\s*:", pol):
    for g in m.groups():
        used |= set(re.findall(r"\w+", g)) - {"self"}
used |= set(re.findall(r"allow_attach\s+(\w+)", pol))
used |= set(re.findall(r"derive_type\s+(\w+)\s+\w+\s+(\w+)", pol)[0]) if "derive_type" in pol else set()
undeclared = used - declared - attributes
check(not undeclared, f"every type in a rule is declared (undeclared: {sorted(undeclared)})")

est = ability_block("estopd_t")
for a in ("pathspace", "public_channel", "able_create", "priority:1-70"):
    check(a in est, f"estopd_t has {a}")
check(any(x.startswith("settypeid:") and "estopd_run_t" in x for x in est),
      "estopd_t may transition to estopd_run_t (settypeid)")
check(re.search(r"derive_type\s+estopd_t\s+run\s+estopd_run_t\s*;", pol), "derive_type estopd_t run estopd_run_t")
check(ability_block("estopd_run_t") == ["nonroot", "priority:1-70"], "estopd_run_t keeps only priority, up to its sentinel (70)")
check("nonroot" in ability_block("estopd_t"), "estopd_t's abilities hold for a non-root estopd (uid 1051)")
check(re.search(r"<SLM:command>/usr/bin/estopd</SLM:command>\s*<SLM:args>[^<]*</SLM:args>\s*<SLM:user>1051:1050</SLM:user>",
                open(os.path.join(ROOT, "target/slm-guardline-qemu-secpol.xml")).read()), "SLM starts estopd as uid 1051, gid 1050")
qb = nocomment(src("target/secpol/qsti-boot.secpol"))
check("*/..." not in qb and not re.search(r"allow_attach\s+\S+\s+\*?/\.\.\.", qb), "boot policy has no attach wildcard over the path space")
check(not re.search(r"/dev/(estop|gpio|slm-guardline)", qb.split("allow_attach slm_t")[0]), "image types may not attach guardline's paths")
check("priority:1-72" in ability_block("gpiosim_t"), "gpiosim_t may run above the stop path (72)")
est_src = open(os.path.join(ROOT, "driver/qnx/estopd.c")).read()
check("sentinel_prio = 70" in est_src and "pulse_prio = 65" in est_src and "in_prio = 66" in est_src,
      "estopd stop path (pulses, inputs, sentinel) defaults above 63, the unprivileged maximum")
check(re.search(r"allow_attach\s+estopd_t\s+/dev/estop\s*;", pol), "estopd_t may attach /dev/estop")
check(re.search(r"mount_point\s+\d+:\d+\s+rw-rw----\s+\{\s*/dev/estop\s*\}\s*;", pol), "mount_point for /dev/estop, rw-rw----")
check(re.search(r'GL_DEVICE_PATH\s+"/dev/estop"', src("include/guardline/estop.h")), "/dev/estop is the device path in estop.h")

code_ables = set(re.findall(r'estopd_ability\("([^"]+)"', src("driver/qnx/estopd.c")))
pol_ables = set(re.findall(r"\bability\s+([\w/]+)\s*;", pol))
check(code_ables == pol_ables == {"guardline/vision", "guardline/reset"},
      f"abilities in code {sorted(code_ables)} == in policy {sorted(pol_ables)}")
check("guardline/vision" in ability_block("zonewatch_t") and "guardline/reset" not in ability_block("zonewatch_t"),
      "zonewatch_t can hold the vision channel but not reset")
check("guardline/reset" in ability_block("guardpanel_t") and "guardline/vision" not in ability_block("guardpanel_t"),
      "guardpanel_t can reset but not send permits")
for t in ("zonewatch_t", "guardpanel_t"):
    check("nonroot" in ability_block(t), f"{t} abilities apply as non-root (runs as uid 1050)")
check(re.search(r"allow\s+guardline_client\s+\{[^}]*estopd_t[^}]*\}\s*:\s*channel connect", pol),
      "clients may connect to estopd")
check(re.search(r"allow\s+zonewatch_t\s+sensor_t\s*:\s*channel connect", pol), "zonewatch may reach the camera service")
check(re.search(r"allow\s+guardpanel_t\s+screen_t\s*:\s*channel connect", pol), "panel may reach the display")

slm_types = set()
for f in glob.glob(os.path.join(ROOT, "target", "slm-*.xml")):
    slm_types |= set(re.findall(r"<SLM:type>(\w+)</SLM:type>", open(f).read()))
settypeid = ",".join(x for x in ability_block("slm_t") if x.startswith("settypeid:"))
for t in sorted(slm_types):
    check(t in declared, f"SLM launches {t}: declared")
    check(t in settypeid, f"SLM launches {t}: slm_t may set it")

# ---- start-up order in estopd ---------------------------------------------
main = src("driver/qnx/estopd.c")
main = main[main.index("int main("):]
def pos(s, needle):
    i = s.find(needle)
    check(i >= 0, f"estopd main calls {needle}")
    return i
p_attach = pos(main, "secpol_resmgr_attach(")
p_able = pos(main, "estopd_ability(")
p_inputs = pos(main, "gl_inputs_start(")
p_watch = pos(main, "rpigpio_watch(")
p_drop = pos(main, "estopd_drop_privileges(")
check(max(p_attach, p_able, p_inputs, p_watch) < p_drop, "privileges dropped after attach, abilities, IST and GPIO events")
check("resmgr_attach(dpp" not in main.replace("secpol_resmgr_attach(", ""), "plain resmgr_attach is not used")
check("if (!perms_from_policy)" in main, "policy-set ownership of /dev/estop is not overwritten")

setup = src("driver/qnx/estopd_setup.c")
drop = setup[setup.index("int estopd_drop_privileges"):]
check(drop.find("secpol_transition_type(") < drop.find("procmgr_ability("), "policy transition tried before any manual drop")
check(re.search(r"secpol_transition_type\(NULL, NULL, 0\) == 0", drop), "transition result is checked")
check("PROCMGR_AOP_DENY" in drop and "PROCMGR_AOP_LOCK" in drop and "PROCMGR_AID_EOL" in drop,
      "manual drop denies and locks the remaining abilities")
check(re.search(r"if \(rc != EOK\)", drop), "manual drop result is checked")
check(drop.find("procmgr_ability(") < drop.find("set_ids_from_arg("), "abilities dropped while still root, before the user switch (non-root cannot change abilities)")

inp = src("driver/qnx/inputs.c")
start = inp[inp.index("int gl_inputs_start"):]
check("sem_wait(&in->started)" in start and "return in->start_err" in start,
      "gl_inputs_start waits for the thread and returns its attach result")
ist = inp[inp.index("static void *ist_thread"):inp.index("int gl_inputs_start")]
check(ist.find("sem_post(&in->started)") > ist.find("InterruptAttachEvent("), "IST reports after attaching")
check(ist.find("InterruptUnmask(") < ist.find("gld_inputs_changed("), "IST unmasks before calling into the GPIO server")

gs = src("gpiosim/gpiosim.c")
msg = gs[gs.index("static int io_msg"):gs.index("static int io_read")]
check("_IO_FLAG_RD" in msg and "_IO_FLAG_WR" in msg, "gpiosim checks read/write access on /dev/gpio/msg (as rpi_gpio does)")
rd = gs[gs.index("static int io_read"):gs.index("static int io_write")]
check("if (ocb->hdr.offset == 0)" in rd and "ocb->text" in rd, "gpiosim reads come from a per-open snapshot taken at offset 0")

# sensorwatch: compiled, resident, and its type cannot start other programs
sw = src("sensorwatch/sensorwatch.c")
check("mlockall(MCL_CURRENT | MCL_FUTURE)" in sw, "sensorwatch locks itself in memory")
check(not re.search(r"\b(fork|spawn\w*|exec\w*|system|popen)\s*\(", nocomment(re.sub(r"/\*.*?\*/", "", sw, flags=re.S))),
      "sensorwatch never forks or execs")
swa = ability_block("sensorwatch_t")
check(swa and not {"spawn", "fork", "prot_exec", "wait"} & set(swa), f"sensorwatch_t has no spawn/fork/exec abilities: {swa}")
secxml = src("target/slm-guardline-qemu-secpol.xml")
check("<SLM:command>/usr/bin/sensorwatch</SLM:command>" in secxml and "/bin/sh" not in secxml,
      "secpol SLM config runs the compiled sensorwatch, no shell components")

# compile the policy if the SDK's secpolcompile is available
sc = shutil.which("secpolcompile")
if sc:
    r = subprocess.run([sc, os.path.join(ROOT, "target/secpol/image-types.secpol"),
                        os.path.join(ROOT, "target/secpol/guardline.secpol"),
                        os.path.join(ROOT, "target/secpol/qsti-boot.secpol")], capture_output=True, text=True)
    check(r.returncode == 0, "secpolcompile accepts the policy: " + (r.stderr.strip() or "ok"))
else:
    print("skip secpolcompile not installed (QNX SDK)")
sys.exit(0 if ok else 1)
