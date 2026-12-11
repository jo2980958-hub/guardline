#!/bin/sh
# Priority cap (procnto -P 20) against the same boot-policy image without it
# (GL_ABLATE_NO_CAP=1 tools/qemu/make_ifs_P20.sh). Run from the host against a booted VM.
#   tests/qemu/ablation_cap.sh SSH_CONFIG LABEL TRIALS [OUTDIR]
# SSH_CONFIG has hosts gl-root (root) and gl-user (qnxuser, uid 1000); /tmp/spin on the
# target is tests/qemu/spin.c. Each trial: root resets the cell to RUN as the panel would
# (guardpanel_t), then the login starts 4 busy loops (one per vCPU) that each ask for
# SCHED_FIFO 63 with sched_setscheduler and spin 3 s at whatever they got. Afterwards root
# reads /dev/estop and gpiosim's plant: did the cell keep running, and if it stopped, why.
C=$1; L=$2; N=${3:-8}; O=${4:-logs/qemu/ablation-claims}
mkdir -p "$O"; out=$O/cap-$L.log
R() { ssh -F "$C" gl-root "$1"; }
U() { ssh -F "$C" gl-user "$1"; }
echo "# $(date -u +%FT%TZ) $L: $(R 'pidin -p 1 arg | tail -1 | tr -s " "')" >> "$out"
t=1
while [ $t -le "$N" ]; do
    ok=0
    for i in $(seq 40); do
        R "on -T guardpanel_t -u 1050:36 sh -c 'echo ack > /dev/estop; echo reset > /dev/estop' 2>/dev/null; sleep 0.5; grep -q '^state *RUN' /dev/estop && grep -q 'relays energised' /dev/gpio/plant" && { ok=1; break; }
        sleep 0.5
    done
    [ $ok = 1 ] || { echo "trial $t void: never reached RUN" >> "$out"; t=$((t + 1)); continue; }
    s=$(U 'id -u; for i in 1 2 3 4; do /tmp/spin 3 63 > /tmp/spin.$i & done; wait; cat /tmp/spin.1 /tmp/spin.2 /tmp/spin.3 /tmp/spin.4')
    st=$(R 'grep -E "^(state|first-out)" /dev/estop; grep -E "^(relays|off_reason)" /dev/gpio/plant' | tr -s ' \n' ' ')
    got=$(echo "$s" | grep -o 'prio=[0-9]*\|refused' | sort | uniq -c | tr -s ' \n' ' ')
    echo "trial $t uid=$(echo "$s" | head -1) spinners: $got| $st" | tee -a "$out"
    t=$((t + 1))
done
