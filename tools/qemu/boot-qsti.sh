#!/bin/sh
# Boot the QNX 8.0 quick-start image (QSTI) headless for guardline from a qcow2 overlay on the extracted disk.
#   tools/qemu/boot-qsti.sh [SSH_PORT]     (port defaults to GL_SSH_PORT; paths from env.sh)
#   GL_IFS=<ifs.bin> boots another IFS on the same disk (e.g. the secure-policy image, see docs/results-qnx.md)
#   GL_SNAPSHOT=1 adds -snapshot: disk writes are thrown away when the VM stops
#   GL_VM_MEM guest memory (default 2G; 1G also runs guardline)
#   GL_VNC=N also serves the guest display on VNC 127.0.0.1:N (for recording; the QEMU monitor's screendump works without it)
# Make the overlay once:  qemu-img create -f qcow2 -b $GL_QSTI/disk-qemu.vmdk -F vmdk $GL_TARGET_DIR/overlay.qcow2
set -eu
. "$(dirname "$0")/env.sh"
Q=$GL_QSTI; p=${1:-$GL_SSH_PORT}; mem=${GL_VM_MEM:-2G}
[ -f "$GL_TARGET_DIR/overlay.qcow2" ] || { echo "no $GL_TARGET_DIR/overlay.qcow2 (set GL_TARGET_DIR)" >&2; exit 1; }
mac=$(grep ^OPT_MACADDR "$Q/options" | cut -d"'" -f2)
cd "$GL_TARGET_DIR"
nohup qemu-system-x86_64 -pidfile qemu.pid -nographic \
 -chardev socket,id=ser0,path=serial.sock,server=on,wait=off,logfile=serial.log -serial chardev:ser0 \
 -monitor unix:monitor.sock,server,nowait \
 -m $mem -smp 4 --enable-kvm --cpu host -drive file=overlay.qcow2,if=ide,id=drv0 \
 -netdev user,id=net0,hostfwd=tcp:127.0.0.1:$p-:22 -device virtio-net-pci,netdev=net0,mac=$mac \
 -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
 -vga none -device virtio-vga-gl -display egl-headless ${GL_VNC:+-vnc 127.0.0.1:$GL_VNC} \
 ${GL_SNAPSHOT:+-snapshot} -kernel "${GL_IFS:-$Q/ifs.bin}" > qemu.out 2>&1 &
for i in $(seq 120); do grep -aq "login:" serial.log 2>/dev/null && break; sleep 1; done
echo "started (pid $(cat qemu.pid 2>/dev/null)), ssh port $p"
