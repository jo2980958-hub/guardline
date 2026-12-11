#!/usr/bin/env python3
"""First contact with a fresh quick-start VM: put the VM key on qnxuser.

The QSTI ships qnxuser with the password "qnxuser" and no authorized_keys, and
ssh will only read a password from a terminal. This opens one password login on
a pty, appends the public key and exits; after it, tools/qemu/ssh.sh works.

    tools/qemu/authorize-key.py [port] [public key]
        port defaults to $GL_SSH_PORT (else 2201), key to $GL_SSH_KEY.pub
"""
import os
import pty
import select
import sys
import time

port = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("GL_SSH_PORT", "2201")
pub = sys.argv[2] if len(sys.argv) > 2 else os.environ.get(
    "GL_SSH_KEY", os.path.expanduser("$GL_TARGET_DIR/guardline_ed25519")) + ".pub"
key = open(pub).read().strip()
if "'" in key:
    sys.exit("public key contains a quote; refusing to paste it into a shell")

remote = ("umask 077; mkdir -p .ssh; grep -qxF '%s' .ssh/authorized_keys 2>/dev/null"
          " || echo '%s' >> .ssh/authorized_keys; echo key-installed" % (key, key))
argv = ["ssh", "-p", port, "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
        "-o", "PubkeyAuthentication=no", "-o", "PreferredAuthentications=password,keyboard-interactive",
        "-o", "LogLevel=ERROR", "qnxuser@127.0.0.1", remote]

pid, fd = pty.fork()
if pid == 0:
    os.execvp(argv[0], argv)

seen = b""
answered = False
deadline = time.monotonic() + 60
while time.monotonic() < deadline:
    ready, _, _ = select.select([fd], [], [], 1.0)
    if not ready:
        continue
    try:
        chunk = os.read(fd, 4096)
    except OSError:
        break
    if not chunk:
        break
    seen += chunk
    if not answered and b"assword" in seen:
        os.write(fd, b"qnxuser\n")
        answered = True
_, status = os.waitpid(pid, 0)
if b"key-installed" in seen:
    print("qnxuser on port %s now accepts %s" % (port, pub))
    sys.exit(0)
sys.exit("key not installed; ssh said: %s" % seen.decode(errors="replace").strip()[-300:])
