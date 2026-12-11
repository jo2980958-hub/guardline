#!/bin/bash
# A uid-1000 FIFO 19 burst that is already running when the sensor service recreates the
# file camera's playback threads (the window sensorwatch closes).
#   tests/qemu/reopen_burst.sh <label> [trials] [spinners] [seconds]
# Each trial:
#   1. reset until RUN;
#   2. qnxuser starts a waiter at 19f that starts <spinners> busy loops (default 4, one per
#      vCPU) for <seconds> (default 8) as soon as /dev/shmem/gl-go appears;
#   3. root, at 30f, SIGKILLs zonewatch (that stop is expected), waits until SLM's new zonewatch
#      has opened camera 2 and claimed the vision channel (the /dev/estop "vision" line shows
#      its pid; the reopen makes the sensor service recreate viewfinder_writer / mp4_readerN /
#      *@EncodedVideoOut at 10r/11r, the playback threads starting as frames flow), creates
#      the go file, then samples /dev/estop every ~100 ms for <seconds>+3 s, asking
#      for a reset whenever the machine is stopped (builtins and the IFS's sleep only).
# The kill is sent from 10r: the sensor service recreates the playback threads at the priority
# of the teardown, so a kill sent from 30f brings them back at 30r/31r (its -p map) and never
# opens the window; from 10r (an ordinary shell's priority) they come back at 10r/11r.
# The spinners' start_ns and sensorwatch's "raised ... mono <ns>" lines are both
# CLOCK_MONOTONIC, so each trial shows that the threads were raised while the burst ran.
# A trial passes when the machine is reset back to RUN while the burst still runs and is
# not stopped again before the end of the sampling.
# GL_NOKILL=1: control run, the same burst with no kill and no reopen.
# Needs /tmp/spin on the target (qcc tests/qemu/spin.c) and GL_ROOT_SSH=1 after lockdown.
VM=${VM:-$(cd "$(dirname "$0")/../../tools/qemu" && pwd)}
label=$1; N=${2:-5}; K=${3:-4}; S=${4:-8}
out=logs/qemu/reopen-burst/$label.log
mkdir -p logs/qemu/reopen-burst
echo "# $(date -u +%FT%TZ) label=$label trials=$N spinners=$K seconds=$S host_load=$(cut -d' ' -f1-3 /proc/loadavg)" >> "$out"

sampler='
old=$(pidin -P zonewatch -F %a | tail -n +2)
[ "'${GL_NOKILL:-0}'" = 1 ] || on -p 10r slay -s KILL zonewatch
w=0; p=""
[ "'${GL_NOKILL:-0}'" = 1 ] && old=none
while [ $w -lt 1500 ]; do
    vis=""
    while read k v; do case $k in vision) vis=$v;; esac; done < /dev/estop
    case $vis in "zonewatch pid "*) p=${vis#zonewatch pid }; p=${p%%,*};; *) p="";; esac
    [ -n "$p" ] && [ "$p" != "$old" ] && break
    w=$((w + 1)); sleep 0.01
done
touch /dev/shmem/gl-go
echo "new_zonewatch $p connected_after_polls $w"
n=0; last=""; log=""
while [ $n -lt '$(((S + 3) * 10))' ]; do
    n=$((n + 1))
    st=""; fo=""
    while read k v; do
        case $k in state) st=$v;; first-out) fo=$v;; esac
    done < /dev/estop
    cur="$st / $fo"
    [ "$cur" != "$last" ] && { log="$log|${n}00ms $cur"; last=$cur; }
    case $st in STOPPED*) echo ack > /dev/estop 2>/dev/null; echo reset > /dev/estop 2>/dev/null;; esac
    sleep 0.1
done
echo "states$log"
'
pass=0
for t in $(seq "$N"); do
    # each trial costs zonewatch a restart; past estopd's cap (-L 5:60000) vision-abandoned
    # latches and refuses reset. The documented operator reset is a driver restart.
    "$VM/root.sh" 'grep -q "^active.*vision-abandoned" /dev/estop && { slay -f estopd; sleep 5; }; true' >/dev/null
    ok=0
    for i in $(seq 60); do
        "$VM/root.sh" 'rm -f /dev/shmem/gl-go; echo ack > /dev/estop 2>/dev/null; echo reset > /dev/estop 2>/dev/null; sleep 0.3; cat /dev/gpio/plant' | grep -q "relays energised" && { ok=1; break; }
        sleep 0.5
    done
    [ $ok = 1 ] || { echo "trial $t void: never reached RUN" | tee -a "$out"; continue; }
    mark=$("$VM/root.sh" 'slog2info -b sensorwatch | wc -l' | tr -d ' ')
    "$VM/ssh.sh" "id -u > /tmp/spin.uid; rm -f /tmp/spin.[0-9]*; on -p 19f sh -c 'while [ ! -e /dev/shmem/gl-go ]; do sleep 0.01; done; for i in \$(seq $K); do /tmp/spin $S > /tmp/spin.\$i & done; wait' 2>&1" &
    waiter=$!
    sleep 1
    p=$("$VM/root.sh" "on -p 30f sh -c '$sampler' 2>&1")
    wait $waiter
    r=$("$VM/ssh.sh" 'cat /tmp/spin.uid /tmp/spin.[0-9]*')
    sw=$("$VM/root.sh" "rm -f /dev/shmem/gl-go; slog2info -b sensorwatch | tail -n +$((mark + 1)) | grep raised | sed 's/.*raised //'")
    states=$(echo "$p" | grep '^states' | tr '|' '\n' | tail -n +2)
    final=$(echo "$states" | tail -1)
    # stops after the first RUN that follows the kill's stop
    after=$(echo "$states" | awk '/STOPPED/ && !stopped {stopped=1; next} stopped && /RUN/ {run=1; next} run && /STOPPED/ {n++} END {print n+0}')
    reset_ms=$(echo "$states" | awk '/STOPPED/ && !s {s=1; next} s && /RUN/ {print $1; exit}')
    burst0=$(echo "$r" | grep -o 'start_ns [0-9]*' | awk '{print $2}' | sort -n | head -1)
    burst1=$(echo "$r" | grep -o 'end_ns [0-9]*' | awk '{print $2}' | sort -n | tail -1)
    prios=$(echo "$r" | grep -o 'prio=[0-9]*' | sort | uniq -c | tr '\n' ' ' | sed 's/  */ /g')
    # each raise: name, latency after thread start, and when it happened relative to the burst start
    raised=$(echo "$sw" | grep ' -> ' | awk -v b0="${burst0:-0}" -v b1="${burst1:-0}" '{
        m = ""; for (i = 1; i <= NF; i++) if ($i == "mono") m = $(i + 1);
        lat = ""; for (i = 1; i <= NF; i++) if ($i == "ms" && $(i + 1) == "after") lat = $(i - 1);
        rel = (m - b0) / 1e6; inb = (m >= b0 && m <= b1) ? "in-burst" : "outside-burst";
        printf "%s %s->%s after %s ms, burst+%.0f ms %s;", $1, $4, $6, lat, rel, inb }')
    in_burst=$(echo "$raised" | grep -o 'in-burst' | wc -l)
    if echo "$final" | grep -q RUN && [ "$after" = 0 ] && [ -n "$reset_ms" ] && [ "${reset_ms%ms}" -le $((S * 1000)) ]; then
        res=PASS; pass=$((pass + 1))
    else
        res=FAIL
    fi
    echo "trial $t $res uid=$(echo "$r" | head -1) spinners:$prios $(echo "$p" | grep new_zonewatch) reset_at=${reset_ms:-never} stops_after_reset=$after raised_in_burst=$in_burst raised=[$raised] states=[$(echo "$states" | tr '\n' ';')]" | tee -a "$out"
done
echo "summary $pass/$N pass" | tee -a "$out"
