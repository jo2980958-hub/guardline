guardline's security policy on the -P 20 quick-start image (QEMU x86_64), 2026-11-15 15:00-15:21 GMT,
host load 3-19. The image boots with no policy; the policy is pushed at run time (README "Build and run", last section).

Lockdown (`../secpol-lockdown.txt`, tools/qemu/target/lockdown.sh):
- binaries root 0555, /usr/share/guardline root 0444; qnxuser writes to estopd, the policy and the zone: Permission denied.
- the QSTI makes qnxuser passwordless root (`%abuild ... NOPASSWD: ALL`) and ships root's password as "root".
  Before: `su` with "root" on a pty gave uid 0. After: `sudo -n id` "a password is required", `su`
  "Authentication error". Root is reachable by ssh key only.

Policy (`check.txt`, tools/qemu/target/secpol-check.sh):
- SLM in slm_t; gpiosim_t, estopd_run_t (estopd transitions from estopd_t), zonewatch_t uid 1050, guardpanel_t
  uid 1050. /dev/estop 1050:1050 0660.
- Refused "Operation not permitted": zonewatch_t and guardpanel_t on gpiosim's /dev/gpio (reading the plant,
  faking e-stop channel A); gpiosim_t reading /dev/estop and sending reset; uid 1000 reading or writing
  /dev/estop; zonewatch_t asking for FIFO 63 (allowed 30); guardpanel_t asking for FIFO 30; uid 1000 at 63f,
  20f and self-raise to 63, and `on -T estopd_t`. Allowed: zonewatch_t uid 1050 reading /dev/estop; uid 1000 at 19f.

Fail-safe under the policy (`../failsafe/secpol-P20.jsonl`, 8 trials, SLM-run, tests/qemu/failsafe.py GL_SLM=1),
fault to relays released: camera stall 278 / 164 ms, vision hang 172 / 134 ms, vision crash 2.1 / 2.6 ms,
driver kill 119 / 118 ms. All 8 released. The 278 ms camera stall is over the 200 ms budget (host load ~15-19).
SLM restarted zonewatch twice and then left it down after a third kill within ~15 s; the script then restarts
the SLM instance (`slm_relaunched_before` in the log, 3 of 8 trials).

19f burst under the policy (`../fifo63/secpol-P20-burst19.log`, 6 trials, uid 1000, 4 spinners at FIFO 19 for 2 s,
host load ~19): all 6 released; 5 stopped heartbeat-late 181-200 ms after the last spinner started, 1 on
zone-occupied. 0 held power.

Limits: processes started before the push (sensor, sshd, shells) are type `default`; root untyped is not
limited by the policy. A reboot drops the policy. QEMU only.

Run of 15 Nov 2026 (host load ~7.6): sensor started at 25r with `-p 25:29:30:31` plus the 25r root watcher in
`secpol-start.sh`. Fail-safe (`../failsafe/secpol-P20-r7.jsonl`, raw `failsafe-r7.txt`, 8 trials, GL_SLM=1, the
script no longer relaunches SLM): camera stall 235 / 231 ms, vision hang 174 / 115 ms, vision crash 1.7 / 1.5 ms,
driver kill 118 / 115 ms. All 8 released, no errors, SLM brought every component back each time. Both camera
stalls are over the 200 ms budget. 19f bursts: see `../fifo63/r7-*.log` (README "Security policy").
