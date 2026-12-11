#!/bin/sh
# Boot-image policy against the same image built without it (tools/qemu/make_ifs_P20.sh with
# and without a policy; same disk, same guardline binaries). Run from the host against a
# booted VM with guardline running (policy image: secpol-start.sh under SLM; no-policy image:
# target/start-qemu.sh, the documented path without a policy).
#   tests/qemu/ablation_policy.sh SSH_CONFIG LABEL [OUTDIR]
# /tmp/squat on the target is tests/qemu/squat.c. Hosts: gl-root (root), gl-user (qnxuser).
# 1. while root kills estopd (SLM starts a new one), the login and then root loop
#    resmgr_attach("/dev/estop") for 6 s: can either put its own server on the path?
# 2. after an e-stop press and release, the login and then root write "reset" (the login
#    also tries granting itself the reset ability with `on -A`): does the cell restart?
C=$1; L=$2; O=${3:-logs/qemu/ablation-claims}
mkdir -p "$O"; out=$O/policy-$L.txt
R() { ssh -F "$C" gl-root "$1"; }
U() { ssh -F "$C" gl-user "$1"; }
exec >> "$out" 2>&1
echo "== $(date -u +%FT%TZ) $L"
R 'pidin -p 1 arg | tail -1 | tr -s " "; ls -l /proc/boot/secpol.bin 2>&1; pidin -f a_n | grep -E "estopd|zonewatch|guardpanel" | tr -s " "; ls -l /dev/estop'
for who in user root; do
    echo "-- squat /dev/estop as $who while estopd restarts"
    ( sleep 1; R 'slay -f estopd' ) &
    if [ $who = user ]; then U 'id -u; /tmp/squat /dev/estop 6; echo exit $?'; else R 'id -u; /tmp/squat /dev/estop 6; echo exit $?'; fi
    wait; sleep 3
    R 'pidin -f a_n | grep estopd | tr -s " "; grep -E "^state" /dev/estop'
done
reset_as() { # label command-run-on-target-via-U-or-R
    R 'on -T guardpanel_t -u 1050:36 sh -c "echo ack > /dev/estop; echo reset > /dev/estop" 2>/dev/null || sh -c "echo ack > /dev/estop; echo reset > /dev/estop" 2>/dev/null; sleep 1; echo 1 > /dev/gpio/5; echo 0 > /dev/gpio/6; sleep 0.5; echo 0 > /dev/gpio/5; echo 1 > /dev/gpio/6; sleep 1.2; grep -E "^state" /dev/estop'
    echo "-- reset as $1"
    if [ "$1" = root ]; then R "$2"; else U "$2"; fi
    sleep 1; R 'grep -E "^state" /dev/estop; grep -E "^relays" /dev/gpio/plant'
}
reset_as user 'exec 2>&1; echo reset > /dev/estop; echo rc=$?'
reset_as user 'exec 2>&1; on -A able=guardline/reset,allow,nonroot sh -c "echo reset > /dev/estop"; echo rc=$?'
reset_as root 'exec 2>&1; echo reset > /dev/estop; echo rc=$?'
