# As qnxuser: try `su -c id root` with password "root" on a pty (su needs a terminal).
import os, pty, time
pid, fd = pty.fork()
if pid == 0:
    os.execvp("su", ["su", "-c", "id", "root"])
out = b""; end = time.time() + 8; sent = False
while time.time() < end:
    try:
        b = os.read(fd, 1024)
    except OSError:
        break
    if not b:
        break
    out += b
    if not sent and b"assword" in out:
        os.write(fd, b"root\n"); sent = True
_, st = os.waitpid(pid, 0)
print(out.decode(errors="replace").strip()); print("su exit status", os.WEXITSTATUS(st) if os.WIFEXITED(st) else st)
