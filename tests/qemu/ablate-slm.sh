#!/bin/sh
# On the boot-policy image, as root: restart guardline's SLM instance with estopd
# swapped for another binary (a comparison build, or the shipped one copied next to
# it, so both run the same way). Everything else is target/slm-guardline-qemu-secpol.xml.
#   sh ablate-slm.sh ESTOPD_PATH [UID:GID] [VAR=value ...]   (extra environment for estopd)
# UID:GID defaults to the shipped 1051:1050. The sensor service is left running.
# GL_ESTOPD_ARGS replaces estopd's arguments (default: the shipped "-v -t 150").
S=/usr/share/guardline
E=$1; U=${2:-1051:1050}; shift; [ $# -gt 0 ] && shift
[ -x "$E" ] || { echo "no estopd at $E"; exit 1; }
for p in $(pidin -f a_n | awk '$2=="slm_t"{print $1}'); do kill $p; done
sleep 1
slay -f zonewatch guardpanel sensorwatch estopd gpiosim 2>/dev/null
sleep 1
env=""; for v in "$@"; do env="$env    <SLM:envvar>$v</SLM:envvar>
"; done
awk -v e="$E" -v u="$U" -v env="$env" -v a="${GL_ESTOPD_ARGS:-}" '
    /name="guardline-estopd"/ { inside = 1 }
    inside && /<SLM:command>/ { sub(/<SLM:command>.*<\/SLM:command>/, "<SLM:command>" e "</SLM:command>") }
    inside && /<SLM:args>/ && a != "" { sub(/<SLM:args>.*<\/SLM:args>/, "<SLM:args>" a "</SLM:args>") }
    inside && /<SLM:user>/ { sub(/<SLM:user>.*<\/SLM:user>/, "<SLM:user>" u "</SLM:user>"); if (env != "") printf "%s", env }
    inside && /<\/SLM:component>/ { inside = 0 }
    { print }' $S/slm-guardline-qemu-secpol.xml > /tmp/slm-ablate.xml
grep -A4 'name="guardline-estopd"' /tmp/slm-ablate.xml | grep -E 'command|args|user|envvar' | tr -s ' ' | tr '\n' ' '; echo
on -T slm_t slm -n /dev/slm-guardline -R 120/min -V /tmp/slm-ablate.xml </dev/null >/tmp/slm-guardline.log 2>&1 &
waitfor /dev/estop 15 || { echo "estopd did not come up"; tail -5 /tmp/slm-guardline.log; exit 1; }
for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do pidin -p zonewatch -f a >/dev/null 2>&1 && break; sleep 1; done
sleep 2
pidin -f a_n | awk '$3 ~ /estopd|zonewatch|guardpanel|gpiosim/ {print $1, $2, $3}' | tr '\n' ';'; echo
