#!/bin/sh
# run a command as root on the guardline QSTI VM: tools/qemu/root.sh 'cmd'   (see env.sh)
# GL_ROOT_SSH=1: ssh as root with the VM key (after lockdown.sh qnxuser has no sudo);
# install the key first with: tools/qemu/root.sh 'h=/data/home; mkdir -p $h/root/.ssh; cp $h/qnxuser/.ssh/authorized_keys $h/root/.ssh/; chmod 700 $h/root/.ssh'
. "$(dirname "$0")/env.sh"
[ "${GL_ROOT_SSH:-0}" = 1 ] && exec $GL_SSH_ROOT "$1"
exec $GL_SSH "echo qnxuser | sudo -S -p '' sh -c '$1'"
