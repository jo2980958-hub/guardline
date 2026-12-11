# guardline security policy

QNX runs one compiled policy for the whole system, and there is no default
policy. `guardline.secpol` holds only guardline's types and rules; it has to be
merged with the image's policy.

1. Get the image's policy source, or generate one with `secpolgenerate` on the
   target (QNX 8.0 Security Guide, "Using secpolgenerate").
2. Replace the stand-in service type names in `guardline.secpol` (`slm_t`,
   `rpi_gpio_t`, `devb_t`, `sensor_t`, `screen_t`, `slogger2_t`) with the names
   that policy uses. Check them on the target with `pidin -f a_n`.
3. Compile on the host:
   `secpolcompile -m -o secpol.bin image-policy.txt target/secpol/guardline.secpol`
   (`-m` makes it re-pushable while developing). Put it in the IFS as
   `/proc/boot/secpol.bin`; the image's start-up script runs `secpolpush`.
4. Start guardline with `target/slm-guardline-pi5.xml`; SLM launches each
   process in its type (`<SLM:type>`) and as uid/gid 1050 where needed.
5. Check: `secpol -f connect -t zonewatch_t`, `ls -l /dev/estop`
   (expect `crw-rw----  root 1050`), and that `echo reset > /dev/estop` from
   a process without `guardline/reset` fails with EACCES.

To check the syntax alone:
`secpolcompile target/secpol/image-types.secpol target/secpol/guardline.secpol`

Status: on the QEMU quick-start image it is merged with `qsti-boot.secpol` (the image's services as
`qsti_t`/`qsti_svc_t`, an explicit attach list, no wildcard), compiled without `-m`
(`tools/qemu/make_qsti_secpol.sh`) and built into the IFS, which pushes it before slm-init
(`tools/qemu/make_ifs_P20.sh <qsti> <out> build/secpol-qsti.bin`). Booted and tested:
`logs/qemu/boot-policy/`. Not yet merged into a Pi 5 image policy.
