#!/bin/sh
# ssh to qnxuser on the guardline QSTI VM: tools/qemu/ssh.sh [cmd...]   (GL_SSH_PORT, GL_SSH_KEY; see env.sh)
. "$(dirname "$0")/env.sh"
exec $GL_SSH "$@"
