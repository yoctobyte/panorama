#!/bin/sh
# PID 1 inside the VM of tools/qemu-console.sh: plexus's own userland on a
# RAM overlay. No systemd: udev for libinput, then panorama-session on tty1
# as root (libseat's built-in seat), then copy the logs out and power off.
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
ROOT=$(tr ' ' '\n' < /proc/cmdline | sed -n 's/^pano.root=//p')
mount -t tmpfs run /run
mount -t tmpfs tmp /tmp
mkdir -p /dev/pts /dev/shm /out
mount -t devpts devpts /dev/pts
mount -t tmpfs shm /dev/shm
mount -t 9p -o trans=virtio,version=9p2000.L out /out
modprobe virtio_gpu; modprobe virtio_input
/usr/lib/systemd/systemd-udevd --daemon
udevadm trigger --action=add; udevadm settle -t 10
mkdir -p /run/user/0 && chmod 700 /run/user/0
export XDG_RUNTIME_DIR=/run/user/0 HOME=/root XDG_CONFIG_HOME=/tmp/config TERM=linux
mkdir -p /tmp/config
set -a; . /out/session.env; set +a
echo "guest: up, $(ls /dev/dri 2>/dev/null | tr '\n' ' ')" > /out/guest.log
# on tty1, as a console login would be
setsid sh -c "exec $ROOT/tools/panorama-session 0 \"\$(cat /out/start.cmd)\" </dev/tty1 >/dev/tty1 2>&1" &
wait $!
echo "guest: session ended" >> /out/guest.log
cp /run/user/0/panorama-session.log* /out/ 2>/dev/null
sync
poweroff -f
