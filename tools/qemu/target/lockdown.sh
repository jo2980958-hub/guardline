#!/bin/sh
# Make the guardline install on the quick-start image root-owned and not
# writable by anyone else, so uid 1000 (qnxuser) or 1050 (guardline's own
# components) cannot replace a binary, the model, the zone or the policy.
# Run as root before secpol-start.sh. Idempotent.
S=/usr/share/guardline
for b in estopd gpiosim zonewatch guardpanel sensorwatch; do
    chown root:root /usr/bin/$b && chmod 555 /usr/bin/$b
done
chown -R root:root $S
find $S -type d -exec chmod 755 {} +
find $S -type f -exec chmod 444 {} +
chmod 555 $S/start-qemu.sh $S/start-pi5.sh $S/secpol-start.sh 2>/dev/null
ls -l /usr/bin/estopd /usr/bin/gpiosim /usr/bin/zonewatch /usr/bin/guardpanel /usr/bin/sensorwatch; ls -lR $S
# Close the quick-start image's passwordless-root hole: qnxuser (uid 1000) is in groups sudo (27) and
# abuild (2001), and /etc/sudoers.d/01-abuild has `%abuild ALL=(ALL:ALL)
# NOPASSWD: ALL`, so the login user could `sudo -n` past the -P 20 cap and the
# policy. Empty both groups' member lists and disable the two group grants.
# Root access for the operator afterwards: ssh as root with a key only
# (PermitRootLogin prohibit-password in a drop-in read before the image's
# `PermitRootLogin no`; password root login stays refused). Needs the key in
# root's authorized_keys under the data home (see tools/qemu/root.sh); then use
# GL_ROOT_SSH=1 tools/qemu/root.sh. QNX sed has no \| alternation: one per group.
H=/data/home
if [ -s $H/root/.ssh/authorized_keys ]; then
    echo "PermitRootLogin prohibit-password" > /etc/ssh/sshd_config.d/00-guardline-root.conf
    chmod 444 /etc/ssh/sshd_config.d/00-guardline-root.conf
    slay -s HUP sshd
fi
for g in sudo abuild; do
    grep -q "^$g:" /etc/group && sed -i "/^$g:/ s/^\($g:[^:]*:[0-9]*:\).*/\1/" /etc/group
done
[ -f /etc/sudoers.d/00-sudo ]   && sed -i 's/^%sudo[[:space:]]/#guardline-lockdown-disabled &/'   /etc/sudoers.d/00-sudo
[ -f /etc/sudoers.d/01-abuild ] && sed -i 's/^%abuild[[:space:]]/#guardline-lockdown-disabled &/' /etc/sudoers.d/01-abuild
# Every other passwordless grant in sudoers.d goes too. The image ships
# /etc/sudoers.d/02-shutdown (`qnxuser ALL=(ALL) NOPASSWD: /usr/bin/shutdown -S reboot|system`):
# with it a login user reboots the cell, and the policy and guardline are gone until root
# restarts them (review 6). Comment out any active line with NOPASSWD, a %group grant or a
# qnxuser grant, in every file; only `root ALL=(ALL:ALL) ALL` in /etc/sudoers stays.
for f in /etc/sudoers.d/*; do
    [ -f "$f" ] || continue
    sed -i -e '/^[^#].*NOPASSWD/ s/^/#guardline-lockdown-disabled /' \
           -e '/^%/ s/^/#guardline-lockdown-disabled /' \
           -e '/^qnxuser[[:space:]]/ s/^/#guardline-lockdown-disabled /' "$f"
done
echo "== active sudoers lines left (expect Defaults + root only) =="
grep -hv '^#' /etc/sudoers /etc/sudoers.d/* | grep -v '^[[:space:]]*$'
# Boot path: the image runs /system/etc/startup/post_startup.sh at the end of every boot.
# Hook guardline's start there (once), so a reboot brings the policy and guardline back
# instead of leaving the cell without either.
P=/system/etc/startup/post_startup.sh
if ! grep -q guardline-boot $P; then
    grep -v '^exit 0$' $P > /tmp/post_startup.new
    echo '# guardline-boot: push the policy and start guardline (added by lockdown.sh)' >> /tmp/post_startup.new
    echo '[ -x /usr/share/guardline/secpol-start.sh ] && /usr/share/guardline/secpol-start.sh </dev/null >/tmp/guardline-boot.log 2>&1 &' >> /tmp/post_startup.new
    echo 'exit 0' >> /tmp/post_startup.new
    cat /tmp/post_startup.new > $P
fi
echo "== boot hook =="; grep -n -A1 guardline-boot $P
echo "== sudo/abuild groups + grants =="
grep -E "^(sudo|abuild):" /etc/group
grep -nE "%(sudo|abuild)" /etc/sudoers.d/00-sudo /etc/sudoers.d/01-abuild
# The quick-start image's root password is "root", so qnxuser could still `su`.
# Lock it: root's shadow hash becomes "*" (no password matches); root stays
# reachable by ssh key only.
grep -q '^root:' /etc/shadow && sed -i 's/^root:[^:]*:/root:*:/' /etc/shadow
echo "== root shadow entry: $(grep '^root:' /etc/shadow | cut -d: -f1-2)"
