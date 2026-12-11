# Settings for the guardline target helpers (sourced). Override any of them in the environment.
#   GL_TARGET_DIR  dir holding overlay.qcow2; serial.sock, monitor.sock, qemu.pid go here  [./target-vm]
#   GL_QSTI        extracted QSTI output dir (ifs.bin, options, disk-qemu.vmdk)           [$GL_TARGET_DIR/qsti/qemu/output]
#   GL_SSH_PORT    host port forwarded to the guest's sshd                                [2201]
#   GL_SSH_KEY     ssh private key authorised for qnxuser on the guest                    [$GL_TARGET_DIR/guardline_ed25519]
GL_TARGET_DIR=${GL_TARGET_DIR:-$PWD/target-vm}
GL_QSTI=${GL_QSTI:-$GL_TARGET_DIR/qsti/qemu/output}
GL_SSH_PORT=${GL_SSH_PORT:-2201}
GL_SSH_KEY=${GL_SSH_KEY:-$GL_TARGET_DIR/guardline_ed25519}
GL_SSH="ssh -i $GL_SSH_KEY -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -p $GL_SSH_PORT qnxuser@127.0.0.1"
# root over ssh with the same key (installed by tools/qemu/target/lockdown.sh's caller; needed once
# the lockdown has removed qnxuser's sudo). GL_ROOT_SSH=1 makes root.sh use it.
GL_SSH_ROOT="ssh -i $GL_SSH_KEY -o IdentitiesOnly=yes -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -p $GL_SSH_PORT root@127.0.0.1"
