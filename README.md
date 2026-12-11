# guardline

guardline is a machine-guarding stop-line driver written as a QNX resource manager:
`/dev/estop`, with a dual-channel e-stop, a relay watchdog and a timer-pulse deadline, running as
a non-root uid under a security policy built into the boot image. The camera can only permit.

A fixed camera watches the danger zone in front of a machine. The vision process is allowed
to keep the machine running only by sending the driver a fresh, numbered, answered permit
for every frame it analyses. The driver, `estopd`, owns the relay outputs at `/dev/estop`.
Without a valid permit inside the deadline, the stop line drops. The same happens if the
vision process crashes, if a person is seen in the zone, if the camera cannot see, if the
hard-wired e-stop or guard door opens, or if the relays stop matching what the driver
commands. Every stop latches, and only a deliberate reset restarts the machine.

It is a device driver on the QNX resource-manager framework, laid out like QNX's own `rpi_gpio`
driver.

![Operator panel, stopped by a person in the zone](docs/screens/stopped-person-in-zone.png)

## Why

- In 2024, 2,426 of the 9,034 severe injury reports filed with federal OSHA involved an
  amputation (27%), and 1,348 of those came from manufacturing. Those reports cover only the
  roughly half of US workers under federal OSHA. ([OSHA 2024 SIR report](https://www.osha.gov/sites/default/files/2024_Annual_Report_of_Fed_OSHA_SIRs.pdf))
- BLS counted 4,100 private-industry amputations with days away from work over 2023-2024,
  1,820 of them in manufacturing. ([BLS SOII R1 2023-24](https://www.bls.gov/iif/nonfatal-injuries-and-illnesses-tables/case-and-demographic-characteristics-table-r1-2023-2024.xlsx))
- Machine guarding (29 CFR 1910.212) is on OSHA's list of the ten most cited standards for
  FY2026, and amputations have their own National Emphasis Program, CPL 03-00-027.
  ([OSHA top 10](https://www.osha.gov/top10citedstandards), [CPL 03-00-027](https://www.osha.gov/sites/default/files/enforcement/directives/CPL-03-00-027.pdf))
- In Great Britain, contact with moving machinery killed 10 of 126 workers in 2025/26
  (provisional) and 60 of 666 over the five years to 2024/25. Employers reported 2,088
  non-fatal machinery injuries in 2024/25, and HSE thinks only about half get reported.
  ([HSE fatal injuries](https://www.hse.gov.uk/statistics/fatals-overview.htm), [RIDDOR by kind](https://www.hse.gov.uk/statistics/assets/docs/ridkind.xlsx))
- On 3 November 2026 HSE fined Duni Poppies Ltd £80,000 after a worker's hand was drawn into
  print rollers on a machine with no interlocked guard.
  ([HSE](https://press.hse.gov.uk/2026/11/05/napkins-manufacturer-fined-after-workers-hand-trapped-in-machinery/))

The law already says what a stop must do. PUWER regulation 11 requires measures that stop
dangerous parts "before any part of a person enters a danger zone". HSE's L22 guidance says
someone leaving a sensed area must not restart the machine on its own. The Supply of
Machinery (Safety) Regulations say releasing an e-stop "must not restart the machinery but
only permit restarting", and that a control link must stop the machine automatically on
"loss of communication". 29 CFR 1910.217 says a presence-sensing failure must block the next
stroke and "shall be indicated by the system". Each of those sentences is a behaviour of
`estopd`. Sources and quotes are in [research/SAFETY-EVIDENCE.md](research/SAFETY-EVIDENCE.md).

**Why a real-time OS.** Safety distance is speed times stopping time: ISO 13855 uses
S = K × T + C with K = 2,000 mm/s for a reaching hand and 1,600 mm/s for a whole body walking in
(the case guardline covers), and the US press rule uses Ds = 63 in/s × Ts. Every 10 ms of software
delay between "person seen" and "relays open" means 16 mm more distance between the guard line and the hazard. The time has to be
bounded, not just usually short, and it has to stay bounded while inference uses all the
CPU. On QNX the driver runs at a fixed SCHED_FIFO priority above the vision process. Its
deadline is a kernel timer pulse. A dead client's descriptor is closed by the kernel, which
the driver sees as a stop. Process isolation means a crashed inference process cannot take
the driver down with it.

## Build and run

- **Platform:** QNX Software Development Platform (SDP) 8.0, build 141.
- **Targets:** x86_64 in a 1 GB QEMU/KVM guest booted from QNX's own 8.0 QSTI disk, its `procnto`
  rebuilt with `-P 20`. aarch64le (Raspberry Pi 5) is cross-built with no warnings
  but has not run yet.
- **Toolchain:** `qcc -Vgcc_ntox86_64` / `-Vgcc_ntoaarch64le` (GCC 12.2) for all C code; zonewatch (C++)
  is compiled with host `clang++` against the QNX apk LLVM libc++ and linked with `qcc`
  (`cmake/qnx-x86_64.cmake`, `cmake/qnx-aarch64le.cmake`, `cmake/qnx-common.cmake`).
- **QNX packages from repo.oss.qnx.com:** ONNX Runtime 1.24.4, libcamapi, SDL2, fetched by
  `tools/sysroot/qnx_sysroot.py` (signature- and hash-checked).

```sh
source ~/qnx800/qnxsdp-env.sh
python3 -I tools/sysroot/qnx_sysroot.py x86_64 --root ~/qnx-sysroot-x86_64
cmake -S . -B build-qnx-x86_64 -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-x86_64.cmake
cmake --build build-qnx-x86_64 -j2
tools/qemu/make_ifs_P20.sh <qsti>/qemu <out>          # quick-start IFS with procnto -P 20
GL_IFS=<out>/ifs-P20.bin GL_VM_MEM=1G tools/qemu/boot-qsti.sh
tools/make-qemu-clip.sh && TARGET_LIBS=... tools/deploy.sh build-qnx-x86_64 <target> [-F ssh_config]
```

Every step follows: host build and tests, the apk sysroot, the QEMU image, the security policy,
lockdown, the boot hook and the on-target test scripts.


> Status, 11 Dec 2026: every process builds for x86_64 and aarch64le with no warnings, and the whole system runs on the x86_64 QEMU quick-start image with the real clip played through the camera framework. The security policy is compiled into the boot image and pushed before slm-init; estopd runs as uid 1051 ([logs/qemu/boot-policy/](logs/qemu/boot-policy/README.md)). Measured results: [docs/results-qnx.md](docs/results-qnx.md). Nothing has run on a Pi 5 or on aarch64 hardware yet.

### Host (Linux): build, test, measure

Needs: CMake 3.16+, GCC or Clang, `ffmpeg` on the path, Python 3 (for the replay test), SDL2
(for the panel; on this machine it comes from Homebrew/Linuxbrew).

```sh
tools/fetch-deps.sh          # ONNX Runtime 1.24.4 into .deps/, YOLOX-tiny into models/ (sha256 checked)
cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build build -j4
(cd build && ctest --output-on-failure)
```

`ctest` runs nine suites (seven until `tools/fetch-deps.sh` has fetched the model):

| Test | What it is |
|---|---|
| `core`, `core_inputs` | 38 unit tests of the safety state machine, including a 200,000-step random-event invariant test and the welded-channel case |
| `vision` | zone geometry, occupancy hold, view check, frozen-feed guard, capture-time stamping, YOLOX letterbox and decode |
| `host_e2e` | 8 scenarios with real processes: person in zone, silent vision, killed vision, killed driver, e-stop with channel mismatch, door and reset button, e-stop wires shorted to 0 V, second vision client |
| `target_files` | the install manifest, start scripts, SLM configs and sensor config agree with each other and with zonewatch's and estopd's options; the QEMU clip has the camera's format |
| `qnx_static` | the security policy, SLM types and estopd start-up order agree (types declared, abilities match, transition before any manual drop, IST ready before the drop) |
| `replay_parity` | the host-vs-QNX replay comparison tool (`tools/replay_parity.py`): frame alignment, skipped frames, start offsets |
| `panel` | renders the panel headless against a live driver and checks the STOP button's colours |
| `replay_courtyard` | zonewatch on the real courtyard clip with estopd_host and a simulated operator; checks that no frame with a person in the zone was answered with RUN (always strict). Its liveness checks (entries while running, back to RUN, vision-closed at exit) need the host zonewatch to meet its 200 ms heartbeat without RT priority; when most clear frames were answered with a stop (a busy host) they print INCONCLUSIVE instead of failing. `GL_REPLAY_STRICT=1` makes them fail |

Latency bench (about 10 minutes, pins itself and its load to CPUs 2 and 3):

```sh
bench/run_host.sh build      # writes bench/results/host-idle.json and host-load8.json
```

Run the whole thing by hand on the host:

```sh
build/plantsim &                                   # relay + watchdog model, creates the GPIO bank
build/estopd_host -v &                             # the driver, host adapter
build/zonewatch --video data/courtyard.mp4 --zone data/courtyard-zone.json &
build/guardpanel --window                          # R reset, S stop, A acknowledge
build/estopctl status                              # same text as `cat /dev/estop` on QNX
build/estopctl sim estop press                     # open both e-stop contacts
build/estopctl sim estop press-a                   # one channel only: a fault after 50 ms
build/estopctl sim door open
```

### QNX 8.0

#### 1. Cross-compile (x86_64 and aarch64le)

Needs the SDP (`~/qnx800`, only read), a host `clang++` 20 or newer (`GL_CLANGXX`, default
clang++-21/22/20 on PATH), and an apk sysroot per arch built by the vendored
`tools/sysroot/qnx_sysroot.py` from https://repo.oss.qnx.com (ONNX Runtime 1.24.4, LLVM libc++,
camapi, SDL2 and their dependencies; signature- and hash-checked, see `tools/sysroot/README.md`).
Sysroot dir: `-DQNX_APK_SYSROOT=<dir>`, else env `QNX_SYSROOT`, else `~/qnx-sysroot-<arch>`; about
600 MB per arch, never committed. From a fresh clone:

```sh
git clone <this repo> guardline && cd guardline
source ~/qnx800/qnxsdp-env.sh
for a in x86_64 aarch64le; do
  python3 -I tools/sysroot/qnx_sysroot.py $a --root ~/qnx-sysroot-$a        # once per arch
  cmake -S . -B build-qnx-$a -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-$a.cmake -DQNX_APK_SYSROOT=$HOME/qnx-sysroot-$a
  cmake --build build-qnx-$a -j2      # estopd gpiosim estopctl zonewatch guardpanel test_core* test_vision
done
secpolcompile -o /tmp/gl.bin target/secpol/image-types.secpol target/secpol/guardline.secpol
```

Compiler routes, both in the one build tree: **qcc** (SDP) compiles and links the C programs
(estopd, gpiosim, estopctl, guardpanel with SDL2, the safety core); **host clang++ + qcc link**
compiles zonewatch (C++, ONNX Runtime, camapi) against the sysroot's libc++ v1 headers and links it
with qcc against `libc++.so.1`. `q++` is not used: a q++ binary that loads ONNX Runtime holds two C++
runtimes and crashes on model load. The vendored generic `tools/sysroot/cmake/qnx-q++.cmake` is there
for a q++-only helper that touches neither ONNX Runtime nor OpenCV.

The first build logs (before the fixes) are in `logs/qnx-build/`. The fixes it needed:
the iofunc helpers take `iofunc_ocb_t *`, so the extended OCB passes `&ocb->hdr`;
`set_ids_from_arg()` is declared in `<secpol/ids.h>` and lives in libsecpol; `zonewatch` must not
be built with `q++` (two C++ runtimes in one process crash ONNX Runtime on model load).
`<sys/rpi_gpio.h>` is not in the SDP; `driver/qnx/gl_rpigpio_proto.h` restates its layout, so
the estopd/gpiosim pair on QEMU checks our copy of the protocol, not the real rpi_gpio.

#### 2. The QEMU target

The quick-start image (`~/qnx800/images/qemu/qnx_sdp8.0_qemu_quickstart_*.tar.gz.*`) is used,
because it has the Sensor Framework, Screen and python3. Boot it headless from a qcow2 overlay
with `-vga none -device virtio-vga-gl -display egl-headless` (Screen must start or the sensor
service does not). Log in as `qnxuser`; root is `sudo`.

VM helpers in `tools/qemu/` take their settings from the environment (`tools/qemu/env.sh`):
`GL_TARGET_DIR` (dir with `overlay.qcow2`, default `$GL_TARGET_DIR`), `GL_QSTI` (extracted image,
default `$GL_TARGET_DIR/qsti/qemu/output`), `GL_SSH_PORT` (default 2201), `GL_SSH_KEY` (default
`$GL_TARGET_DIR/guardline_ed25519`). `tools/qemu/boot-qsti.sh [port]` boots it; `tools/qemu/ssh.sh` and
`tools/qemu/root.sh 'cmd'` run commands as qnxuser / root; `tests/qemu/*.sh` use them.

Make the clip and install everything (files go where `target/install.manifest` says; the
ONNX Runtime libraries the image lacks go to `/usr/lib`):

```sh
tools/make-qemu-clip.sh                          # build-qnx-x86_64/guardline.mov, 40 s, 768x576, 10 fps, ~710 MB
ssh <target> 'ls /proc/boot /lib /usr/lib' > target-libs.txt
TARGET_LIBS=target-libs.txt ROOT_CMD='echo qnxuser | sudo -S -p "" sh -c' \
  tools/deploy.sh build-qnx-x86_64 <user@target> [-F ssh_config]
```

`deploy.sh` unlinks each destination file before unpacking, because writing over a running binary on
QNX fails with "Resource busy". The running processes keep their old copies until they exit, so restart
them afterwards (`slay estopd zonewatch guardpanel gpiosim` under SLM, or reboot the VM). On a locked-down
image, run `lockdown.sh` again after a deploy: the unpacked binaries are 0755 until it makes them 0555.

The clip is stored as BGRA bytes: the file camera hands the stored bytes to camapi unchanged as
`CAMERA_FRAMETYPE_BGR8888`, which `camera_defs.h` defines as B, G, R, A. An ARGB file arrives
with its channels rotated (`logs/qemu/camera-colour/`).

#### 3. Run on QEMU

```sh
sh /usr/share/guardline/start-qemu.sh      # as root
```

This restarts the sensor service with `target/sensor-qemu.conf` (camera unit 2 plays
`guardline.mov`) at priority 21, then starts a second SLM instance with
`target/slm-guardline-qemu.xml`: gpiosim (root), estopd (on this no-policy path, starts as root, ends as uid 1050 with
only the priority ability), zonewatch and guardpanel (uid 1050, each given only its own
guardline ability by `on -A`). Under the boot policy (below; `logs/qemu/boot-policy/`) estopd is started by SLM as uid 1051 and never runs as root. Stop that SLM by its pid; `slay slm` also kills the system SLM.

This no-policy path (`start-qemu.sh`) runs SLM with its default recovery limit, 2 restarts a minute
(`slm -R`): a process that dies a third time within a minute stays down, and with zonewatch down the
machine stays stopped. The security-policy path (section "Priority cap image", `secpol-start.sh`) runs
SLM with `-R 120/min` instead, and there estopd's own cap ends a crash loop: the 5th vision loss in 60 s
latches `vision-abandoned` (`-L 5:60000`), cleared only by restarting estopd.

Driving the inputs by hand, through gpiosim:

```sh
cat /dev/estop
echo 1 > /dev/gpio/5                # channel A opens alone -> stop, then a fault after 50 ms
echo 0 > /dev/gpio/5                # the channels agree again, but the fault stays latched
echo ack > /dev/estop               # refused (EAGAIN): the circuit has not proved itself
echo 1 > /dev/gpio/5 ; echo 0 > /dev/gpio/6   # press: A opens (HIGH), B closes (LOW)
echo 0 > /dev/gpio/5 ; echo 1 > /dev/gpio/6   # release
echo ack > /dev/estop               # accepted now; then reset as usual
cat /dev/gpio/plant                 # what the relay model is doing
```

#### 4. The QEMU test runs (scripts in `tests/qemu/`, raw output in `logs/qemu/`)

Copy the scripts to the target and run them as root:

| Script | What it does |
|---|---|
| `test_core`, `test_core_inputs`, `test_vision` | the unit tests, cross-built (`unit-tests.txt`) |
| `replay-camera.sh OUT [frames] [prio]` | the clip through camapi, permit per frame, simulated operator resetting every 100 ms. Compare with the host log: `tools/replay_parity.py host=... qnx=...` |
| `failsafe.py OUT.jsonl [n]` | camera stall, vision hang, vision crash and driver kill, each injected in RUN; time to relays released. `tools/failsafe_summary.py`. Stop the guardline SLM instance first and start only `on -p 72f gpiosim -w 120 -P 72`: the script starts estopd, the sensor and zonewatch itself (with the SLM up every trial reports `never reached RUN`) |
| `privilege.sh OUT` | estopd as uid 1050; which uid/ability combinations may reset, stop and claim the vision channel |
| `slm_restart.py OUT.jsonl` | SIGKILL each process under SLM; restart time and driver state |
| `latency-trace.sh OUT [passes] [hogs]` | tracelogger (user events only) during a replay, optionally with busy loops at priority 10. On the host: `traceprinter -f trace.kev > trace.txt; tools/kev_to_latency.py trace.txt` |

#### 5. Run on a Raspberry Pi 5 (not done yet)

The quick-start image already runs `rpi_gpio` on `/dev/gpio`. Wiring (BCM numbers, all
overridable with `estopd -m`):

| Signal | GPIO | Header pin | Electrical meaning |
|---|---|---|---|
| K1 coil | 17 | 11 | HIGH = energised = power permitted |
| K2 coil | 27 | 13 | HIGH = energised |
| Stop request to machine controller | 22 | 15 | HIGH = brake now |
| Watchdog toggle | 23 | 16 | feeds a retriggerable monostable in the coil supply |
| E-stop channel A | 5 | 29 | NC contact to 0 V, pulled up: LOW = healthy |
| E-stop channel B | 6 | 31 | NO contact to 0 V, pulled up: HIGH = healthy (antivalent to A) |
| Guard door switch | 13 | 33 | NC contact to 0 V: LOW = closed |
| Reset button | 26 | 37 | NO contact to 0 V: LOW = pressed |
| Relay feedback | 19 | 35 | K1 and K2 NC auxiliary contacts in series to 0 V: LOW = both released |

The Pi cannot switch relay coils directly. Drive K1/K2 through a transistor or relay-driver board,
and put the monostable (for example a 74HC123 or a dedicated watchdog relay) in the coil supply, so
the relays drop if the toggling stops.

**An LED demo without the monostable is not fail-safe.** rpi_gpio keeps a pin at the last level
written, so if estopd dies while running, the "relay" LEDs stay lit. SLM restarts estopd, and a
restarted estopd drives the coil pins LOW before anything else. Until it restarts (about a second,
set by `<SLM:repair backoff>`), the outputs stay wrong. Say so in any video that uses LEDs, or fit
the monostable.

```sh
sh /usr/share/guardline/start-pi5.sh         # SLM with target/slm-guardline-pi5.xml
```

`target/slm-guardline-pi5.xml` runs estopd, zonewatch (`--camera 3`, Camera Module 3) and guardpanel
in their security types, as uid 1050 where they need no root. The types come from
`target/secpol/guardline.secpol`, which must be merged into the image's policy first
(`target/secpol/README.md`).

#### 6. Trace events

estopd emits `TraceEvent()` user events: 1 permit received, 2 line written, 3 state change,
4 inputs changed, 5 deadline serviced, 10 GPIO edge pulse, 11 IST wake-up; gpiosim emits 20 on
relay transitions; zonewatch emits 30 when it has a camera frame (with the camera-stamp-to-arrival
time) and 31 when it has decided, just before the permit goes.

### Still to do

1. Pi 5 with rpi_gpio and Camera Module 3: wiring, e-stop edge to coil line with tracelogger and a
   logic analyser, and the aarch64 binaries run for the first time.
2. Build the same boot-image policy for the Pi's IFS, with the Pi image's own service types.
3. The IST mode of estopd (`-I`) has not run: QEMU has no GPIO interrupt to attach to.

### Priority cap image (-P 20) with the security policy built in, on QEMU

End to end, from a host with the SDK in `~/qnx800` and the QSTI extracted to `$GL_TARGET_DIR/qsti`
(section 2). Every file used is in the repo; nothing is edited on the VM by hand.

1. Policy: `tools/qemu/make_qsti_secpol.sh` compiles `target/secpol/image-types.secpol`,
   `target/secpol/guardline.secpol` and `target/secpol/qsti-boot.secpol` into `build/secpol-qsti.bin`,
   without `-m`, so once pushed it cannot be replaced. `guardline.secpol` gives zonewatch_t `priority:1-30`:
   zonewatch's libcamapi client threads ask for more than the cap, and `camera_start_viewfinder` fails without
   it. (The no-policy config, `target/slm-guardline-qemu.xml`, grants the same through
   `on -A nonroot,allow,inherit,priority:1-30`.)
2. IFS with the cap and the policy:
   `tools/qemu/make_ifs_P20.sh $GL_TARGET_DIR/qsti/qemu $GL_TARGET_DIR/p20 build/secpol-qsti.bin`
   (use a new, empty out dir each time). It takes the vendor IFS, adds `-P 20` to procnto (non-root threads
   cannot go above 19 unless an ability allows it), adds `secpol.bin` and `secpolpush` to `/proc/boot`, puts
   `secpolpush` in the IFS start-up script just before slm-init, and gives every component of the image's
   `slm.cfg` a type, because slm refuses an untyped component once a policy is in force: `qsti_svc_t` for the
   five services that switch to a service uid (slogger2, devb, random, pipe, dumper), `qsti_t` for the rest.
   `qsti-boot.secpol` grants those two types root's usual abilities (only `qsti_svc_t` also as non-root, and
   no login can enter it), the custom abilities the image's servers check (`vfs/mount-blk` and others; mount
   fails without it), and an `allow_attach` list of exactly the paths the image registers, with no wildcard.
   Nothing outside guardline's types may attach `/dev/estop`, `/dev/gpio/...` or `/dev/slm-guardline`. The
   script stops with an error if `dumpifs` fails, the extracted tree is short, the procnto line or slm-init
   line was not found, a component was left untyped, or the image does not read back with `-P 20`,
   `secpol.bin` and `secpolpush`; it ends with `ok: .../ifs-P20-secpol.bin`. Without the third argument it
   builds the plain `-P 20` image (`ifs-P20.bin`, no policy).
3. Boot: `GL_IFS=$GL_TARGET_DIR/p20/ifs-P20-secpol.bin GL_VM_MEM=1G tools/qemu/boot-qsti.sh`. The serial
   console shows `---> Loading guardline security policy` before slm-init's first line.
4. Deploy (`tools/deploy.sh`; the manifest installs `slm-guardline-qemu-secpol.xml`, `secpol-start.sh` and
   `lockdown.sh` to `/usr/share/guardline/`). No policy file goes on the disk.
5. Root key login for the operator, then lock down (as root, once; it survives reboots on the overlay disk):
   `tools/qemu/root.sh 'h=/data/home; mkdir -p $h/root/.ssh; cp $h/qnxuser/.ssh/authorized_keys $h/root/.ssh/; chmod 700 $h/root/.ssh'`
   then `tools/qemu/root.sh 'sh /usr/share/guardline/lockdown.sh'`. It makes the binaries root 0555 and
   `/usr/share/guardline` root 0444, takes qnxuser out of the `sudo` and `abuild` groups and disables the image's
   `%abuild ... NOPASSWD: ALL` grant (otherwise uid 1000 is passwordless root), and allows root over ssh by key
   only. From then on use `GL_ROOT_SSH=1 tools/qemu/root.sh ...`.
6. Start under the policy. After `lockdown.sh` (step 5) this happens on every boot by itself:
   lockdown.sh adds a call to `secpol-start.sh` to the image's `/system/etc/startup/post_startup.sh`,
   and about 10-20 s after boot guardline is up (the machine is STOPPED until then; the policy has been in
   force since before the first service started).
   Before lockdown, or to restart by hand:
   `GL_ROOT_SSH=1 tools/qemu/root.sh 'sh /usr/share/guardline/secpol-start.sh'`. It starts the sensor service,
   checks that a policy is in force (`on -T slm_t true`; without one it starts nothing and the relays stay
   open), and runs our SLM in `slm_t` with `slm-guardline-qemu-secpol.xml`: gpiosim_t (root, `-g 1050` gives
   group 1050 its `/dev/gpio/msg` node), estopd_t then estopd_run_t (uid 1051, gid 1050, not root),
   zonewatch_t (uid 1050, gid 521), guardpanel_t (uid 1050, gid 36). `/dev/estop` comes up 1050:1050 0660.
   SLM runs with `-R 120/min` so a crash-looping zonewatch keeps being restarted. The
   sensor service runs at 25r with `-p 25:29:30:31` (`GL_SENSOR_PRIO`, `GL_SENSOR_P`), and SLM runs
   `sensorwatch` (compiled, `sensorwatch/sensorwatch.c`; root, `sensorwatch_t`, 25r), because a vision restart recreates the file-camera
   playback threads (`viewfinder_writer`, `mp4_readerN`, `eueN@EncodedVideoOut`) at 10r/11r. Every 20 ms (`-t`)
   it reads the sensor service's threads with `DCMD_PROC_TIDSTATUS` on `/proc/<pid>/ctl` (the type has
   `xprocess_query` for this) and raises only the playback threads, by thread id, with `SchedSet()`, when they are below 25; the rest keep the `-p` map.
   estopd runs with `-t 150` here (heartbeat deadline 150 ms; the default is 200), see README "Camera stall". estopd latches `vision-abandoned` after 5 vision losses
   in 60 s (`-L 5:60000` default, `-L 0` off); restart estopd (`slay estopd`, SLM brings it back) to clear it.
   Do not `slay slm`: that also kills the image's own SLM.
   Leak check: `GL_ROOT_SSH=1 tests/qemu/leak_cycles.sh 30` (FreeMem and Screen/sensor data every 5 kills).
7. Check: copy `tools/qemu/target/secpol-check.sh` over and run it as root (`logs/qemu/secpol/check.txt`).
   Restart-window squat: build `tests/qemu/squat.c` with qcc, run `squat /dev/estop 8` as qnxuser and
   `slay -s KILL estopd` as root a second later (`logs/qemu/boot-policy/`). Dual-channel e-stop:
   `GL_SLM=1 python3 estop_channels.py OUT.jsonl 3` (tests/qemu/estop_channels.py, next to failsafe.py).
8. Fail-safe trials under SLM: `GL_SLM=1 python3 failsafe.py OUT.jsonl 2` on the target (tests/qemu/failsafe.py;
   it starts nothing and never relaunches SLM; a component SLM did not bring back within 30 s is reported as
   an error; `GL_SLM_GAP` seconds between trials, default 2). The trials' own vision hangs and crashes reach
   estopd's restart cap; when `/dev/estop` shows `vision-abandoned` before a trial, the script does the
   documented operator reset (`slay estopd`, waits for SLM's new estopd) and records `cap_cleared: true`.
   Root cannot reset under the policy, so the script resets as the panel would (`on -T guardpanel_t -u 1050:36`).
   19f burst: `PRIO=19 VM=... tests/qemu/fifo63_attack.sh <label> N 4 2` with `GL_ROOT_SSH=1` exported.

Results: `logs/qemu/secpol/README.md`.

## Write a fail-safe resource manager in 5 steps

The pattern under `/dev/estop`, step by step. Each step names the code that does it and a command
we ran on the boot-policy QEMU image, with its output copied from `logs/qemu/boot-policy/`.

**1. Attach the device so that only your type may own the name.** `secpol_resmgr_attach()`
(`driver/qnx/estopd.c:339`) instead of `resmgr_attach()`, so the policy sets owner and mode. The policy
(`target/secpol/guardline.secpol`) has `allow_attach estopd_t /dev/estop;` and
`mount_point 1050:1050 rw-rw---- { /dev/estop } ;`, and no wildcard attach for anyone else. Check: a login
loops `resmgr_attach("/dev/estop")` (`tests/qemu/squat.c`) while root kills the driver
(`restart-squat-qnxuser.txt`):

```
squat: uid 1000, 3983 attempts on /dev/estop in 8.0 s, 0 succeeded
crw-rw----  1 1050 1050 0,   1 2026-12-11 09:43 /dev/estop
state     STOPPED power-up
```

**2. Check a custom ability on every message that can make things go.** estopd creates
`guardline/vision` and `guardline/reset` (`estopd.c:304-305`), and `estopd_client_has()`
(`driver/qnx/estopd_setup.c:20`) asks the kernel with `ConnectClientInfoAble()` before a claim or a reset
(`driver/qnx/estopd_io.c:66`, `:114`, `:151`); a permit counts only on the descriptor that made the claim
(`:137`). Being root is not enough (`after-trials.txt`):

```
== root of the image (qsti_t) writes reset to /dev/estop:
bash: line 1: echo: write error: Permission denied
== the same reset from a process in guardpanel_t, uid 1050:
rc=0
```

**3. Make the deadline a kernel timer pulse.** `estopd_make_timer()` (`estopd_setup.c:40-51`) ties a
`timer_create()` to a pulse on the dispatch channel, and `rearm()` (`estopd.c:89-107`) sets it with
`TIMER_ABSTIME` to the next permit deadline after every message. A hung client sends nothing, so the
pulse fires and the relays drop. `GL_SLM=1 python3 failsafe.py OUT.jsonl 2` on the target, vision hung
(fields from `failsafe-nonroot-estopd.jsonl`):

```
vision-hang  first_out heartbeat-late  off_reason coil  92.243 ms
vision-hang  first_out heartbeat-late  off_reason coil  108.818 ms
```

**4. Treat a closed descriptor as a stop.** When a process dies the kernel closes its file descriptors,
so `io_close_ocb()` (`estopd.c:190`) on the permitting client's OCB releases the relays at once. No
heartbeat has to time out. Same run, vision killed (same file):

```
vision-crash  first_out vision-closed  off_reason coil  2.848 ms
vision-crash  first_out vision-closed  off_reason coil  1.919 ms
```

**5. Put the policy in the boot image.** `tools/qemu/make_qsti_secpol.sh` compiles the policy and
`tools/qemu/make_ifs_P20.sh` adds `secpol.bin` (read-only) and a `secpolpush` line before slm-init, so
SLM starts the driver in its own type, as uid 1051 (`policy-at-boot.txt`):

```
12:---> Loading guardline security policy
22:slm: [COMMAND] startup 'all'
secpolpush: failed to push policy: File exists
estopd       estopd_run_t   uid 1051 gid 1050
```

The last two lines: root cannot replace the policy at run time, and the driver never runs as root.
What a dead driver does (the relay watchdog drops power, SLM restarts it `STOPPED power-up`) is in
"The safety behaviour" below.

## What is built

```
camera ─▶ zonewatch ──devctl(PERMIT) per frame──▶ estopd (/dev/estop) ──MsgSend──▶ rpi_gpio (/dev/gpio/msg)
          (ONNX Runtime)                          safety core                       K1 K2 coils, watchdog
                                                     ▲   ▲                           e-stop A/B, door, reset,
guardpanel ─devctl(STATUS/RESET/STOP)────────────────┘   └── edge pulses ◀───────────  relay feedback
```

| Part | What it does |
|---|---|
| `driver/qnx/estopd.c`, `estopd_io.c`, `estopd_setup.c` | the resource manager: `/dev/estop` attach, timers and close handling; the read/write/devctl handlers; start-up, abilities, privilege drop |
| `driver/qnx/hw_rpigpio.c` | GPIO backend: a client of rpi_gpio's `/dev/gpio/msg` message protocol |
| `driver/qnx/inputs.c` | input thread: edge pulses from rpi_gpio, or its own IST on an interrupt vector |
| `core/gl_core.c`, `gl_requests.c`, `gl_config.c` | the safety state machine: no I/O, no clock, all time passed in, fully unit-tested |
| `driver/gl_driver.c` | glue shared by the QNX driver and the host adapter: lock, apply outputs before replying |
| `gpiosim/gpiosim.c` | QEMU stand-in for rpi_gpio: same protocol, plus a model of the relays and watchdog |
| `vision/` | `zonewatch`: camera (libcamapi on QNX, a file on the host), YOLOX-tiny on ONNX Runtime, the zone rule, the frozen-feed and view checks, one permit per frame |
| `target/` | security policy rules, SLM configs (launch in type, restart on death), sensor config, install manifest, start scripts |
| `panel/guardpanel.c`, `panel_gfx.c` | the operator panel (SDL2) |
| `driver/host/`, `sim/`, `bench/` | Linux host adapter, relay model and latency bench, used for tests and measurement |

### The safety behaviour

- **Fail-safe by default.** Power is on only in RUN. The driver starts STOPPED with "power-up"
  latched. The relay coils are held through a retriggerable monostable that estopd keeps
  toggling every 10 ms. If estopd dies, hangs or is starved, the relays release on their own
  (measured: within 50 ms of a SIGKILL, host).
- **Heartbeat with proof of freshness.** Every permit carries a strictly increasing sequence
  number, the answer to the nonce from the previous reply, and the capture time of the frame it
  describes. A permit about a frame older than 300 ms is rejected. A thread stuck replaying "all
  clear" cannot keep the machine running. If no valid permit arrives within 200 ms (`-t`; the QEMU
  security-policy config uses 150 ms, see "Camera stall" below), a kernel timer stops the machine;
  there is no polling loop.
  - Capture time is the camera's frame timestamp on QNX (`vision/source_camapi.cpp`). With a
    file source, it is the time the frame was due on the playback schedule. Either way, a frame
    that sits in a queue while inference falls behind ages and gets rejected.
- **Frozen camera.** A feed that stops advancing is caught two ways. Byte-identical frames, or
  frame timestamps that do not advance, flag the view as frozen after two repeats: 200 ms at
  10 fps. A feed frozen but re-encoded (frames not byte-identical) is caught by the
  pixel-statistics test after 12 frames, 1.2 s at 10 fps. Until then that feed can send "clear"
  permits, so this 1.2 s is part of T in S = K × T + C for that failure, which is 1.9 m at
  K = 1,600 mm/s. A deployment should use the camera's own frame counter to close that gap.
- **Closing is stopping.** If the vision process exits or is killed, the kernel closes its
  descriptor, `io_close_ocb` runs, and the line drops at once (measured: 0.22 ms median on
  host, against a 200 ms deadline).
- **Dual-channel e-stop, antivalent.** Channel A is a normally-closed contact (healthy LOW) and
  channel B a normally-open one (healthy HIGH), so the two pins sit at opposite levels. Either
  channel showing "pressed" stops the machine at once. If they disagree for more than 50 ms,
  the circuit is faulty and the driver latches a fault: a short of both wires to 0 V shows up
  this way. A discrepancy fault can only be acknowledged after an e-stop press and release
  that both channels followed. Agreeing again is not enough, because a welded contact agrees
  as soon as the other channel closes. This follows the input pattern of ISO 13849 Category 3
  (two channels, cross-monitoring, fault latching). The decision logic itself runs as one
  process on one CPU, so it is not a two-channel safety controller.
- **Relay feedback.** The NC auxiliary contacts of K1 and K2 must follow the commanded output
  within 100 ms. A welded contact or a relay that never pulls in latches a fault. A reset is
  refused while feedback says a contact is still closed.
- **Latched stops, deliberate reset.** Leaving the zone does not restart anything. A reset is
  accepted only when every cause is gone, the vision channel is live, and three consecutive
  frames have confirmed the zone clear. The reset button acts on release, after a press of
  0.1 to 5 s, so a bounce or a jammed button does not count. Faults need an acknowledgement
  first.
- **First-out.** The cause that started the stop stays latched and is shown, with any causes
  that are present now.
- **Stop categories.** Category 0 by default. Category 1 is configurable for vision stops: a
  stop request goes to the machine controller and power is cut after a set ramp. An e-stop
  during the ramp cuts power at once.
- **The camera says when it cannot see.** A dark scene, a blocked lens, a frozen feed or a
  camera knocked off its reference all clear the VIEW_OK flag. The driver treats that as a
  stop, not as "nobody there".

The vision process is deliberately not trusted as a safety function. It is a channel that can
only *permit*. Any failure of it, or of anything between it and the relays, removes the
permit.

## Where the QNX-specific code is

| QNX technology | Where | Functions |
|---|---|---|
| Resource manager | `driver/qnx/estopd.c`, `estopd_io.c`, `estopd_priv.h` | `resmgr_attach`, `iofunc_func_init`, `iofunc_attr_init`, `iofunc_mount_init` with an extended OCB (`IOFUNC_OCB_T`, `ocb_calloc`), `iofunc_read_verify`, `iofunc_write_verify`, `iofunc_devctl_default`, `iofunc_close_ocb_default`, `resmgr_msgget`, `_RESMGR_PTR`, `dispatch_create_channel`, `dispatch_block`, `dispatch_handler` |
| devctl interface | `include/guardline/estop.h` | `DCMD_ESTOP_*` built with `__DIOT`/`__DIOF`/`__DIOTF`; `client/gl_client_qnx.c` calls `devctl()` |
| Timers as pulses | `estopd.c`, `estopd_setup.c` | `pulse_attach`, `message_connect`, `SIGEV_PULSE_INIT`, `timer_create(CLOCK_MONOTONIC)`, `timer_settime(TIMER_ABSTIME)` for the heartbeat deadline; a periodic timer for the watchdog tick |
| Message passing to another driver | `driver/qnx/hw_rpigpio.c` | `MsgSend` of `_IO_MSG` messages (`RPI_GPIO_SET_SELECT`, `WRITE`, `READ`, `PUD`, `ADD_EVENT`) to `/dev/gpio/msg` |
| Secure events | `hw_rpigpio.c` | `MsgRegisterEvent`, `SIGEV_MAKE_UPDATEABLE`; gpiosim delivers with `MsgDeliverEvent` |
| Interrupt handling (IST) | `driver/qnx/inputs.c` | `ChannelCreate(_NTO_CHF_PRIVATE)`, `ConnectAttach`, `MsgReceivePulse`; IST mode: `InterruptAttachEvent(SIGEV_INTR)`, `InterruptWait`, `InterruptUnmask` |
| Real-time priorities | `estopd.c`, `inputs.c` | `pthread_setschedparam(SCHED_FIFO)`, `PTHREAD_EXPLICIT_SCHED`; priority-inheriting mutex in `driver/gl_driver.c` |
| Security policy | `estopd.c`, `estopd_setup.c`, `target/secpol/` | per-process types; custom abilities `procmgr_ability_create("guardline/vision")` and `"guardline/reset"`, checked per request with `ConnectClientInfoAble`; `secpol_resmgr_attach` with a `mount_point` rule for `/dev/estop`; `secpol_transition_type` to the `derive_type ... run` type, and only without a policy, `procmgr_ability` deny-and-lock |
| Supervision | `target/slm-guardline-*.xml` | SLM launches each process in its type and uid (`<SLM:type>`, `<SLM:user>`; estopd as uid 1051 on the QEMU policy image; the no-policy QEMU config uses `on -A able=...,allow,nonroot -u 1050`), waits for `/dev/estop`, restarts on death (`<SLM:repair>`) |
| Camera | `vision/qnx/source_camapi.cpp` | libcamapi event mode: `camera_open`, `camera_enable_viewfinder_event` with a pulse, `MsgReceivePulse`, `camera_get_viewfinder_buffers`, `camera_return_buffer`; Sensor Framework `file_camera` unit on QEMU (`target/sensor-qemu.conf`) |
| Tracing and logs | `estopd.c`, `inputs.c`, `gpiosim.c`, `vision/zonewatch.cpp`, `source_camapi.cpp` | `TraceEvent(_NTO_TRACE_INSERTSUSEREVENT)` at frame in hand, decision, permit, line write, state change, input edge, relay change; read back with `tracelogger` + `traceprinter` (`tools/kev_to_latency.py`); `slog2_register`, `slog2f` |
| Usage message | `target/estopd.use` | `use estopd` |

The design follows `rpi_gpio`: a resource manager that owns the pins, a high-priority interrupt
thread with `InterruptAttachEvent` and `InterruptWait`, clients registering an event with
`RPI_GPIO_ADD_EVENT`, and privileges dropped after start-up. On a Pi 5, estopd is a *client* of
rpi_gpio and never maps the RP1 registers itself.

## Results on QNX 8.0 (x86_64 QEMU)

Every process builds for x86_64 and aarch64le with no warnings, and the whole system has run on
the QNX 8.0 quick-start image under QEMU (KVM, 4 vCPUs). The camera input is the real clip played
by the Sensor Framework's file camera and read through libcamapi. These are virtual-machine
numbers, measured 13 Nov 2026; details and raw logs: [docs/results-qnx.md](docs/results-qnx.md),
`logs/qemu/`. **Every QNX number in this README is from QEMU. Nothing has run on a Pi 5
yet; that run is still to do, and until then the board-level claims (rpi_gpio, the hardware
monostable, the Camera Module 3) are untested.**

- **Same decisions as the host.** One pass of the clip: 4 zone entries while running, 4 stops,
  and "person in zone" agreed with the host on 400 of 400 frames. Over three passes: 15 entries,
  15 stops, no frame with a person in the zone answered with RUN.
- **Fail-safes, 20 trials each, fault to relays released:** vision process crashes 2.2 ms median
  (the kernel closes its descriptor), vision hangs 156 ms median and 200 ms max (heartbeat
  deadline), camera service frozen 236 ms median and 262 ms max, estopd killed 46 ms median and
  50 ms max (the watchdog, with the 50 ms relay-model hold). 80 of 80 stopped. With the 120 ms
  hold QEMU now uses (`gpiosim -w 120`), estopd killed releases in about 114 ms (112, 115, 116 ms
  on 14 Nov). The board's hardware monostable is sized for about 50 ms; not measured.
- **Under load, priorities hold.** With 8 busy loops at the default priority on all 4 CPUs,
  zonewatch at priority 20 kept 10 frames a second (inference median 74 ms idle, 84 ms
  loaded), 11 of 11 entries stopped the machine, and it ran again 12 times. The same load on
  Linux kept the machine stopped for good. Camera timestamp to coil line, measured with
  tracelogger: median 94 ms idle and 114 ms loaded, max 154 and 207 ms. The driver's part,
  permit received to relays released, was under 0.04 ms.
- **An unprivileged user cannot hold the machine in RUN by hogging the CPU.** A uid-1000 user
  may run at SCHED_FIFO 63. On an earlier build, 4 such busy loops froze the whole stop path
  (all of it was at or below 63) and in 3 of 12 trials the relays stayed energised for the full
  2 s attack. The stop path now runs above 63 (timer pulses 65, inputs 66, and a stall-watchdog
  thread at 70 that enforces the heartbeat deadline on its own), with the matching priority
  ability in the security policy. In 25 trials on the new build, the oldest permit seen while
  the relays were energised was 200 ms (the heartbeat bound), and none ended in FAULT
  ([details](docs/results-qnx.md#unprivileged-sched_fifo-63-attack-14-nov-2026)).
- **Supervision.** SLM restarts each process after a SIGKILL. A restarted estopd always comes
  up `STOPPED power-up`. With the default limit (2/min) SLM gave up on zonewatch after the third
  quick kill and the cell could not be reset. `secpol-start.sh` now runs `slm -R 120/min` (every
  component has a 1 s back-off): on 15 Nov, 5 SIGKILLs in 13 s and then 4 in 9 s each got a new
  zonewatch, the machine stayed stopped while it was down, and reset to RUN once it was back
  (`logs/qemu/slm-restart/`). Each restart used to cost about 22 MB in Screen (the camera's
  viewfinder window). zonewatch now opens the camera with no window (`CAMERA_IMGPROP_CREATEWINDOW=0`):
  over 30 SIGKILL/restart cycles on 15 Nov Screen's data stayed at 56 MB and FreeMem went 1420 -> 1415 MB
  (`logs/qemu/r9/leak-30.log`; that run was on a 2 GB VM).
  Re-run on the 1 GB VM: 15 SIGKILL/restart cycles, FreeMem 413 -> 418 MB of 1023 MB, flat
  (`logs/qemu/r10/leak-15-1G.log`). A vision process that keeps dying is still not watching the zone,
  so estopd caps it: the 5th vision loss inside 60 s latches `vision-abandoned` (estopd `-L n[:ms]`),
  a condition only an estopd restart clears. On the VM, reset was refused and the panel read "Vision
  abandoned - machine held STOPPED" ([screen](docs/screens/qemu-vision-abandoned.png),
  `logs/qemu/r9/restart-cap.txt`).
- **No root.** On the boot-policy image (policy in the IFS, pushed before the first service;
  `logs/qemu/boot-policy/`), SLM starts estopd as uid 1051 gid 1050 in `estopd_t`, and it ends in
  `estopd_run_t` with only the priority ability; after 4 SLM restarts it is still uid 1051. Root's
  `secpolpush` is refused, root of the image cannot write `reset`, and while estopd was killed and
  restarted a qnxuser loop of `resmgr_attach("/dev/estop")` failed 3,983 times in 8 s (root of the
  image: 3,971); the new estopd came back on `/dev/estop`, `STOPPED power-up`. 8 fail-safe trials
  under it released in 1.9-231 ms. On the no-policy path estopd ends as uid 1050 with only the
  priority ability, a uid-1050 process can reset only if it was given `guardline/reset` and hold the
  vision channel only with `guardline/vision`, and `on -A` grants these per process. An earlier
  build pushed the same policy at run time instead: each component ran in its own type, and other types were
  refused on `/dev/gpio` and `/dev/estop`, uid 1000 at FIFO 20 and 63. Under it, 8 fail-safe trials
  released the relays in 2-278 ms (one camera stall over the 200 ms budget at host load ~19). In that
  first run (before the sensor priority fix below; historical, not the current result) 6 uid-1000
  FIFO-19 bursts all stopped the cell, none held power (`logs/qemu/secpol/README.md`).
  Those 19f stops came from the sensor service: its camera threads run at 10r, 11r and 20r, below
  or at the user cap, so 4 x 19f spinners starved the frame path and the 200 ms heartbeat deadline
  fired (raising screen or devb-eide to 25r did not help; raising sensor did). `secpol-start.sh`
  now starts the sensor service at 25r with `-p 25:29:30:31` (a 30r start made `startViewfinder` fail),
  so the threads it creates at start sit above the cap. 15 Nov: 5 bursts of 4 x 19f for 2 s
  after a fresh start: 3 kept RUN, 2 stopped on zone-occupied (a person in the clip), 0 heartbeat-late
  (`logs/qemu/fifo63/r7-sensorP25-fresh.log`). That alone did not survive a zonewatch restart: the
  service recreated its camera threads at 10r/11r and 4 of 4 bursts stopped heartbeat-late at 152-200 ms
  (`r7-sensorP25-after-restart.log`). The recreated threads are the file camera's playback threads
  (`viewfinder_writer` 10r, `mp4_reader` and `ue@EncodedVideoOut` 11r); they came back at 10r/11r with
  no viewfinder window too, so they are not Screen's, and the sensor's `-p` map does not reach them
  (`logs/qemu/r9/sensor-threads-no-watcher.txt`). No root fix was found. SLM therefore runs
  `sensorwatch` (a compiled, mlocked C watcher, `sensorwatch/sensorwatch.c`) as root in its own type,
  `sensorwatch_t` (schedule/priority/spawn, plus `xprocess_query` so it can read the service's threads),
  at 25r. Every 20 ms it reads the service's threads through `/proc/<pid>/ctl` (`DCMD_PROC_TIDSTATUS`)
  and raises with `SchedSet()` only those playback threads, by
  thread id, when they are below 25; the other sensor threads keep the priorities the `-p` map gave them
  (30r, 29r, 21r, ...). The sensor service publishes no event for a camera reopen that we could wait on,
  so it is still a poll (20 ms). Measured on the 1 GB VM after a zonewatch SIGKILL: playback threads 10r/11r
  on reopen, 25r within 3 s, ScreenPoster 30r and IspPreview 29r unchanged
  (`logs/qemu/r10/sensorwatch-targeted.txt`). With the earlier shell version (15 Nov), 5 of 5 bursts after a zonewatch restart kept RUN, 0 heartbeat-late
  (`logs/qemu/fifo63/r9-final-after-restart.log`), and 4 fail-safe trials all released the relays:
  camera stall 172 ms, vision hang 130, vision crash 2.6, driver kill 117 (`logs/qemu/r9/failsafe-r9-final.jsonl`).
  The compiled watcher raises the recreated threads 2-19 ms after a reopen. A first test of a 19f burst
  right after a camera reopen (10 Dec, host load 18-26, `tests/qemu/reopen_burst.sh`,
  `logs/qemu/reopen-burst/`) still gave heartbeat-late stops: safe, but not yet the availability we want. One control run with no restart
  (`dev6-nokill.log`) also stopped heartbeat-late at host load 26, so on this overloaded shared host part of the
  effect is the host, not the reopen. Every case was a stop, never a run.
- **Camera stall (15 Nov, 1 GB VM).** Target: relays released within 200 ms. Result:
  **9 of 10 under 200 ms, worst 219 ms.** Why it is not 10 of 10: a stall is caught by the heartbeat
  deadline, and the deadline counts from the last permit. A frame captured just before the stall is
  still inferred (74-84 ms median on this VM) and permitted, so the release time is the deadline plus
  that in-flight work. With the 200 ms default that gave 208-233 ms in 3 of 4 earlier samples. The QEMU
  security-policy config now runs estopd with `-t 150` (the clip is 10 fps, 100 ms per frame). Measured
  under SLM (`GL_SLM=1 failsafe.py`, host load 5-7): 10 camera stalls, 137-219 ms (median 167); vision
  hang 50 and 71 ms, vision crash 2.0 and 1.7 ms, estopd killed 116 and 113 ms; 18 of 18 released, none
  void (`logs/qemu/r10/failsafe-run.log`). Before a trial the harness clears `vision-abandoned` (the
  trials' own vision losses reach the 5-in-60 s cap) with the documented operator reset, an estopd
  restart (3 times here). Healthy video at `-t 150`, 120 s soak with resets: 0 heartbeat-late stops
  (15 zone-occupied from the clip's pedestrian; `logs/qemu/r10/hb-soak-150.txt`).
  We also tried `-t 125`: 10 of 10 stalls under 200 ms (78-173 ms), but the same 120 s soak had 4 false
  heartbeat-late stops on healthy video (`logs/qemu/r10/t125-run.log`), so we kept 150. Getting the
  last sample under 200 ms needs a faster frame rate or faster inference (a shorter in-flight frame),
  not a tighter deadline.
- **Camera stall on the boot-policy image (11 Dec, estopd uid 1051).** Result: **6 of 12 under 200 ms**, 122-231 ms,
  median 196 (`logs/qemu/boot-policy/camera-stall-10.jsonl`: 10 trials, 6 under, worst 224; plus 227 and 231 in
  `failsafe-nonroot-estopd.jsonl`). All 12 released via the coil line, first-out `heartbeat-late`. Host load 3-10 on 22
  CPUs, 26% busy (`host-load-stall10.txt`), so not the host. Permits arrive every 100 ms median (77-137,
  `permit-cadence.jsonl`); release minus the 150 ms deadline puts the last permit 28 ms before to 74 ms after the
  freeze: the in-flight frame described above, the same mechanism behind the November 219 ms.

### Permit side against stop side (ablation, 11 Dec 2026)

`tools/build-ablation.sh` builds the same estopd with `GL_ABLATE_STOP_SIDE`: closing the vision descriptor is no
longer a stop, and there is no permit deadline (run with `-t 600000`). That is a camera that can only ever say
"stop". It goes to `build-qnx-ablate/` and is never installed. `tests/qemu/ablation.sh` runs it and the shipped
driver through the same faults on one QEMU image (quick-start, no policy, 1 GB), estopd started fresh per trial,
relays watched for 5 s:

| fault (5 trials each) | shipped estopd, `-t 150` | stop-side build |
|---|---|---|
| vision process killed | 5 of 5 released, 1.51-1.59 ms | 0 of 5, still `RUN` |
| vision process hung | 5 of 5, 94-111 ms | 0 of 5, still `RUN` |
| camera frozen | 5 of 5, 99-181 ms | 0 of 5, still `RUN` |

Raw records: `logs/qemu/ablation/ablation.jsonl`.

### Every other claim, one safeguard removed at a time

The same idea for the rest of the design, on the boot-policy image (estopd uid 1051 under SLM). Each comparison
removes exactly one thing and is never installed: `tools/build-ablation.sh` (`GL_ABLATE_RESET_ABILITY`,
`GL_ABLATE_MISMATCH_LATCH`), `GL_ABLATE_NO_CAP=1 tools/qemu/make_ifs_P20.sh`, or one SLM line.
`tests/qemu/ablate-slm.sh` swaps the estopd binary, user or arguments under the same SLM config and secpol types.

| claim | removed | shipped | removed |
|---|---|---|---|
| only the panel may restart after a stop | the `guardline/reset` check | vision process and root: 0 of 10 restarts; panel 5 of 5 | 10 of 10 restarts |
| a one-channel e-stop fault latches | the latch | welded-contact case: 0 of 10 restarts | 10 of 10 restarts with one channel dead |
| estopd is not root | uid 1051 (run as uid 0) | code inside estopd: 0 of 6 probes allowed | 5 of 6 (zone file, its own binary, SLM config, `/usr/bin`, `/etc/shadow`) |
| policy compiled into the boot image | the policy | root: 0 of 2,966 attaches on `/dev/estop`, reset refused | 2,976 of 2,976 attaches, reset restarts the cell |
| `procnto -P 20` | the cap | a login's FIFO-63 loops refused; 0 of 8 late-permit stops | loops at 63; 8 of 8 stops, the camera starved |

Every stop in the last row still released the relays. With the cap gone and estopd's stop path also lowered to 62,
the relay watchdog's monostable released them in 4 of 6 trials, the coil line in 2. A login (uid 1000) could not
take `/dev/estop` on either image; the policy is what refuses root. The probe also found that SLM leaves its
supplementary group 0 on every child, so the shipped estopd could read `/etc/shadow`; the QEMU SLM config now sets
`<SLM:groups>` per component. Details and raw records: `logs/qemu/ablation-claims/`.

### Minimum guard distance (ISO 13855)

Where the camera's zone boundary has to sit follows from the stop times above. ISO 13855 gives
S = K × T + C; for whole-body detection with the camera watching the floor, K = 1600 mm/s and
C = 1200 mm. `tools/guard_distance.py` takes T as one frame interval (the person arrives just after a
capture) plus the slowest camera-timestamp → coil-line time traced on QNX, and prints S
(`logs/qemu/guard-distance.txt`):

| Run (tracelogger, QNX 8.0 QEMU) | Zone stops | Camera → coil, worst | T | S |
|---|---|---|---|---|
| Idle (`logs/qemu/latency-idle/`) | 15 | 154.3 ms | 254.3 ms | **1607 mm** |
| 8 busy loops (`logs/qemu/latency-load8/`) | 11 | 206.6 ms | 306.6 ms | **1691 mm** |

Relay drop-out and the machine's own stopping time add to T (`--relay-ms`, `--machine-stop-ms`); each
extra millisecond moves the boundary out 1.6 mm. A machine that takes 200 ms to stop, plus 20 ms relays, gives 2043 mm under load.
Because the QNX stop path held its priorities under load, the loaded figure is only 84 mm wider than idle.

## Results on the Linux host adapter

Measured 5 Nov 2026 on an Intel Core Ultra 7 155H, Linux 7.0, ordinary (non-real-time)
scheduling, with the rig pinned to two CPUs. "Coil line" is the time estopd wrote the coil
GPIO LOW, as stamped in the simulated GPIO bank. Raw data: `bench/results/`.

| Stop path (trials, idle / loaded) | Idle median | Idle max | Loaded median | Loaded max |
|---|---|---|---|---|
| Person-in-zone permit → coil line (200) | 0.015 ms | 2.4 ms | 0.020 ms | 0.052 ms |
| Heartbeat deadline → coil line, overshoot past 200 ms (100) | 0.011 ms | 0.19 ms | 0.008 ms | 0.065 ms |
| Vision process SIGKILL → coil line (100) | 0.22 ms | 0.52 ms | 0.15 ms | 1.9 ms |
| E-stop contacts open → coil line (200) | 0.063 ms | 0.30 ms | 0.034 ms | 0.079 ms |
| estopd SIGKILL → relays released by the watchdog (50) | 45 ms | 50 ms | 45 ms | 50 ms |

"Loaded" means 8 busy-loop processes sharing the rig's 2 CPUs. Ordinary Linux scheduling
favours processes that wake from sleep over ones that never sleep, so this load hardly touches
a driver that spends almost all its time blocked. A worse case, such as inference running at a
higher priority or memory and I/O pressure, is what the QNX runs with fixed priorities are for.
p99 values and the relay-model times are in the JSON files.

With the real vision process in the loop on the real clip (idle), 12 of 12 zone entries stopped
the machine. The median from frame capture to coil line was 74 ms, nearly all of it decoding and inference; the
driver's share was 0.03 ms. Under the same load, inference slowed to a 357 ms median, past the
200 ms deadline, and the machine never ran. That is safe, but useless, and it is what fixed
priorities on QNX are for. Details: [docs/results.md](docs/results.md).

Tests: `ctest` runs nine suites (seven until `tools/fetch-deps.sh` has fetched the model; table under "Build and run"): 38 core unit tests (including a
200,000-step random-event invariant check and the welded-channel case), 14 vision tests, 8
multi-process host scenarios, consistency checks of the target files and the security policy, a
rendered-panel check, and a replay on real footage. In that replay, 4 entries into the zone while
running produced 4 stops, and no frame showing a person in the zone was answered with RUN.

### Honest limits

- None of this is certified, and a camera with a COCO-trained detector is not an ISO 13849 or
  IEC 61496 safety device. The design puts the vision on the permit side so that its failures
  stop the machine. It still cannot stop a machine for a person it does not see. The detector
  is known to lose people lying down (body angle past about 45 degrees).
- Reset relies on vision saying the zone is clear. A person hidden behind the machine inside the
  zone reads as clear. The reset station must have a direct view of the whole zone, as IEC 62046
  practice requires for presence-sensing devices, and the operator is responsible for looking.
- On QEMU the policy is compiled into the quick-start IFS and pushed before the first service
  starts; guardline itself is started by a start-up hook, so for the 10-20 s before it runs the
  machine is simply STOPPED. Without any policy (the plain `start-qemu.sh` path), each process gets
  only its own ability through `on -A`, but any root process could claim both.
- The demo footage is real, but it shows a courtyard, not a machine cell. The zone is drawn on a
  walkway.
- The QNX numbers come from QEMU on a shared desktop, not from a Pi 5 or an industrial PC.
  The aarch64 build has not run anywhere yet, and estopd's IST mode has not run (QEMU has no GPIO
  interrupt). On QEMU, estopd and gpiosim share our copy of the rpi_gpio message layout, so the
  real rpi_gpio is still untested.
- On QEMU the relay model's hold window is 120 ms, not 50 ms, so host vCPU stalls on a busy
  machine do not trip it (they did, and latched `FAULT relay-feedback`). On the Pi 5 the
  monostable is a hardware part and gpiosim is not used.
- The watchdog monostable and relay feedback are modelled in software (`plantsim`,
  `gpiosim`). On hardware they are components you have to fit.

## Repository

```
include/guardline/   estop.h (driver interface), view.h (vision -> panel page)
core/                safety state machine + text formats
driver/              gl_driver (shared), pins, qnx/ (estopd, rpi_gpio backend, inputs), host/ (adapter)
gpiosim/             QEMU GPIO server
client/              client library (QNX devctl / host socket), vision channel helper
vision/              zonewatch
panel/               guardpanel, fonts (IBM Plex, SIL OFL), stb_truetype (public domain)
sim/ bench/ tests/   host relay model, latency bench, tests
target/              secpol policy, start scripts, usage message
cmake/               QNX toolchain files
data/                demo clip (OpenCV vtest, Apache-2.0) and its zone
```

Licence: MIT (see `LICENSE`). Third-party: ONNX Runtime (MIT, fetched, not committed),
YOLOX-tiny weights (Apache-2.0, fetched), IBM Plex (SIL OFL 1.1), stb_truetype (public domain),
the OpenCV sample clip (Apache-2.0).
