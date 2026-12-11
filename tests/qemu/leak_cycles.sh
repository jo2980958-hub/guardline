#!/bin/sh
# N SIGKILLs of zonewatch under SLM; memory sample before, every 5 kills, after.
# usage: GL_ROOT_SSH=1 tests/qemu/leak_cycles.sh 30 > logs/qemu/r9/leak.log
N=${1:-30}; R="$(dirname "$0")/../../tools/qemu/root.sh"
sample() {
  $R 'echo "== $(date +%T) '"$1"'"; pidin info | head -1 | sed "s/BootTime.*//";
      for p in screen sensor slm zonewatch; do pidin -P $p mem 2>/dev/null | awk -v p=$p "NR==2{d=\$7} NR>1{n++} END{print p, \"threads\", n, \"data\", d}"; done;
      sed -n "/^vision/p;/^permits/p;/^state/p" /dev/estop'
}
sample "before"
i=1
while [ $i -le $N ]; do
  $R 'old=$(pidin -P zonewatch -F %a | sed -n 2p); slay -s KILL zonewatch; t=0;
      while [ $t -lt 300 ]; do n=$(pidin -P zonewatch -F %a 2>/dev/null | sed -n 2p);
        [ -n "$n" ] && [ "$n" != "$old" ] && grep -q "last permit [0-9]* ms" /dev/estop && break; sleep 0.1; t=$((t+1)); done;
      echo "kill '"$i"' old $old new $n wait ${t}00ms"'
  [ $((i % 5)) -eq 0 ] && sample "after $i kills"
  i=$((i+1))
done
sleep 5; sample "end (+5 s)"
