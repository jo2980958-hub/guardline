#!/bin/bash
# The uid-1000 SCHED_FIFO 63 starvation attack, N trials.
#   tests/qemu/fifo63_attack.sh <label> [trials] [spinners] [seconds]
# Each trial: reset until the relays are energised (RUN), then, as qnxuser
# (uid 1000), start <spinners> busy loops at FIFO <prio> (default 63) for
# <seconds>. The spinners are forked by a launcher that itself runs at FIFO
# <prio> (`on -p 63f sh -c ...`), so all of them start within a few ms; a
# launcher at the ssh shell's priority 10 is starved by zonewatch (20) and the
# last spinner then starts seconds after the first.
# PRIO=63 SELF=1 makes each spinner raise itself with sched_setscheduler
# instead (shows a procnto -P refusal per spinner).
# Stop latency = /dev/gpio/plant changed_ns - the LAST spinner's start_ns
# (full starvation), also logged after the first (same CLOCK_MONOTONIC).
# Raw lines to logs/qemu/fifo63/<label>.log.
# VM helpers: tools/qemu/{root,ssh}.sh (VM dir, port and key from GL_TARGET_DIR, GL_SSH_* there; see tools/qemu/env.sh).
VM=${VM:-$(cd "$(dirname "$0")/../../tools/qemu" && pwd)}
label=$1; N=${2:-10}; K=${3:-4}; S=${4:-2}; P=${PRIO:-63}
out=logs/qemu/fifo63/$label.log
mkdir -p logs/qemu/fifo63
echo "# $(date -u +%FT%TZ) label=$label trials=$N spinners=$K seconds=$S host_load=$(cut -d' ' -f1-3 /proc/loadavg)" >> "$out"
for t in $(seq "$N"); do
    ok=0
    for i in $(seq 40); do
        "$VM/root.sh" 'echo ack > /dev/estop 2>/dev/null; echo reset > /dev/estop 2>/dev/null; sleep 0.3; cat /dev/gpio/plant' | grep -q "relays energised" && { ok=1; break; }
        sleep 0.5
    done
    [ $ok = 1 ] || { echo "trial $t void: never reached RUN" | tee -a "$out"; continue; }
    [ -n "$HBMON" ] && { "$VM/root.sh" "on -p 80f /tmp/hbmon $((S+2)) > /tmp/hbmon.out" & sleep 0.3; }
    if [ -n "$SELF" ]; then
        r=$("$VM/ssh.sh" "id -u; for i in \$(seq $K); do /tmp/spin $S $P > /tmp/spin.\$i & done; wait; cat /tmp/spin.*")
    else
        r=$("$VM/ssh.sh" "id -u; on -p ${P}f sh -c 'for i in \$(seq $K); do /tmp/spin $S > /tmp/spin.\$i & done; wait' 2>&1; cat /tmp/spin.*")
    fi
    [ -n "$HBMON" ] && wait
    p=$("$VM/root.sh" 'cat /dev/gpio/plant; cat /dev/estop | head -3; [ -n "'$HBMON'" ] && cat /tmp/hbmon.out')
    first=$(echo "$r" | awk '/start_ns/{print $2}' | sort -n | head -1)
    start=$(echo "$r" | awk '/start_ns/{print $2}' | sort -n | tail -1); uid=$(echo "$r" | head -1)
    prios=$(echo "$r" | grep -o 'prio=[0-9]*\|refused' | sort | uniq -c | tr '\n' ' ' | sed 's/  */ /g')
    ch=$(echo "$p" | awk '/changed_ns/{print $2}')
    rel=$(echo "$p" | awk '/^relays/{print $2}')
    if [ "$rel" = released ] && [ -n "$start" ] && [ "$ch" -ge "$start" ] 2>/dev/null; then
        ms=$(( (ch - start) / 1000000 )); msf=$(( (ch - first) / 1000000 ))
    else
        ms=NA; msf=NA
    fi
    spread=$(( (start - first) / 1000000 ))
    line="trial $t uid=$uid stop_after_last_ms=$ms stop_after_first_ms=$msf start_spread_ms=$spread spinners:$prios relays=$rel $(echo "$p" | tr '\n' ' ' | sed 's/  */ /g')"
    echo "$line" | tee -a "$out"
done
