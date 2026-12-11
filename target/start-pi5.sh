#!/bin/sh
# Start guardline on a Raspberry Pi 5 (QNX 8.0.5 quick-start image).
# Files are where tools/deploy.sh puts them (target/install.manifest).
# rpi_gpio already runs and owns /dev/gpio. The processes run in their
# security types, so the merged policy (target/secpol/) must be loaded;
# without one, use start-qemu.sh's no-policy form (estopd -o, no types).
# Not yet run on a Pi 5.
set -e
[ -e /dev/gpio/msg ] || { echo "rpi_gpio is not running (/dev/gpio/msg missing)"; exit 1; }
slm -n /dev/slm-guardline /usr/share/guardline/slm-guardline-pi5.xml &
waitfor /dev/estop 10
cat /dev/estop
