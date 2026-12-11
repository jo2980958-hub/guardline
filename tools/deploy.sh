#!/bin/sh
# Install guardline on a QNX target over ssh, following target/install.manifest.
#
#   tools/deploy.sh <qnx-build-dir> <user@host> [ssh/scp options, e.g. -F ssh_config]
#
# Stages every manifest file at its target path, adds the shared libraries the
# target lacks (ONNX Runtime and its dependencies, from the apk sysroot, listed
# by tools/sysroot/deploy_list.py against TARGET_LIBS = `ls /proc/boot /lib /usr/lib`
# from that target), copies one tar and unpacks it at / as root.
# On the quick-start image the login user is qnxuser and root is reached with
# sudo: set ROOT_CMD='echo qnxuser | sudo -S -p "" sh -c'.
set -e
cd "$(dirname "$0")/.."
B=$1; T=$2
[ -n "$B" ] && [ -n "$T" ] || { echo "usage: tools/deploy.sh <qnx-build-dir> <user@host> [ssh options]"; exit 2; }
shift 2
ROOT_CMD=${ROOT_CMD:-sh -c}
DEPLOY_LIST=${DEPLOY_LIST:-tools/sysroot/deploy_list.py}
ARCH=${ARCH:-x86_64}
SYSROOT=${QNX_SYSROOT:-$HOME/qnx-sysroot-$ARCH}   # the apk sysroot the build used

# the stage holds the ~710 MB clip plus the libraries, twice (tree + tar): point TMPDIR at a
# disk with ~1.5 GB free if /tmp is a small tmpfs. It is removed on exit.
stage=$(mktemp -d "${TMPDIR:-/tmp}/gl-stage.XXXXXX")
trap 'rm -rf -- "$stage" "$stage.tar" "$stage.libs.tar"' EXIT
grep -v '^#' target/install.manifest | grep '=' | while IFS='=' read -r dest src; do
    case "$src" in build:*) src="$B/${src#build:}";; esac
    [ -f "$src" ] || { echo "missing: $src"; exit 1; }
    mkdir -p "$stage$(dirname "$dest")"
    cp "$src" "$stage$dest"
done
chmod -R go-w "$stage"
chmod 755 "$stage/usr/bin/"*
if [ -n "$TARGET_LIBS" ]; then
    python3 -I "$DEPLOY_LIST" "$ARCH" "$B/zonewatch" "$B/guardpanel" "$B/estopd" \
        --sysroot "$SYSROOT" --target-libs "$TARGET_LIBS" --tar "$stage.libs.tar" >/dev/null
    mkdir -p "$stage/usr/lib"
    tar xf "$stage.libs.tar" -C "$stage/usr/lib"
fi
# files only (no directory entries), owned by root, so unpacking at / never
# changes the mode or owner of an existing directory such as /usr
(cd "$stage" && find . -type f | sort | tar cf "$stage.tar" --owner=0 --group=0 --no-recursion -T -)
# Unlink every destination first: on QNX, writing over a running binary (estopd,
# zonewatch, ...) fails with "Resource busy". Unlinking is allowed; a running
# process keeps its old copy until it exits, and the new file is a fresh inode.
# Restart the components (or reboot) afterwards so they run the new binaries.
rmlist=$(cd "$stage" && find . -type f | sed 's#^\.##' | sort | tr '\n' ' ')
scp -q "$@" "$stage.tar" "$T:guardline-install.tar" </dev/null
ssh "$@" "$T" "f=\$PWD/guardline-install.tar; $ROOT_CMD \"rm -f $rmlist && tar xf \$f -C / && chown 521:521 /data/share/sensor/guardline.mov\" && rm \$f" </dev/null
echo "installed $(find "$stage" -type f | wc -l) files on $T"
