#!/bin/sh
# Panorama on a real console, in a VM (IDEAS 92): DRM/KMS on virtio-gpu,
# libseat (its built-in seat), libinput via udev. No image to keep: the VM
# boots plexus's own kernel and mounts plexus's / read-only over 9p, with a
# RAM overlay on top; the build, foot, fonts are the same files.
#
#   tools/qemu-console.sh build          make work/qemu/{vmlinuz,initrd} (once; sudo for the kernel)
#   tools/qemu-console.sh run OUT START  boot; panorama-session 0 "sh OUT/start.sh"-style:
#       OUT    a host directory, shared read-write as /out (results, logs)
#       START  the startup command for Panorama inside the VM
#     The QEMU monitor is OUT/monitor.sock (sendkey, screendump); the serial
#     console goes to OUT/console.log. Returns when the VM powers off (the
#     session ended) or after QEMU_TIMEOUT seconds (default 300).
# Env: QEMU_EXTRA (more qemu args), PANORAMA_SESSION_ENV (env for the session).
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
Q=$ROOT/work/qemu
K=$(uname -r)

build() {
	mkdir -p "$Q"
	sudo cp "/boot/vmlinuz-$K" "$Q/vmlinuz" && sudo chown "$(id -u):$(id -g)" "$Q/vmlinuz"
	I=$(mktemp -d)
	mkdir -p "$I/bin" "$I/mod" "$I/proc" "$I/sys" "$I/dev" "$I/host" "$I/upper" "$I/root"
	cp /usr/bin/busybox "$I/bin/"
	for m in netfs 9pnet 9pnet_virtio 9p overlay; do
		f=$(modinfo -n "$m")
		case "$f" in *.zst) zstd -qdc "$f" > "$I/mod/$m.ko" ;; *) cp "$f" "$I/mod/$m.ko" ;; esac
	done
	cat > "$I/init" <<'EOF'
#!/bin/busybox sh
/bin/busybox --install -s /bin
mount -t proc proc /proc; mount -t sysfs sys /sys; mount -t devtmpfs dev /dev
for m in netfs 9pnet 9pnet_virtio 9p overlay; do insmod /mod/$m.ko; done
mount -t 9p -o trans=virtio,version=9p2000.L,ro,cache=loose host /host
mount -t tmpfs -o size=1g tmp /upper
mkdir -p /upper/u /upper/w
mount -t overlay -o lowerdir=/host,upperdir=/upper/u,workdir=/upper/w overlay /root
mount --move /proc /root/proc; mount --move /sys /root/sys; mount --move /dev /root/dev
exec switch_root /root "$(cat /root/proc/cmdline | tr ' ' '\n' | sed -n 's/^pano.init=//p')"
EOF
	chmod +x "$I/init"
	(cd "$I" && find . | cpio -o -H newc --quiet | gzip -1) > "$Q/initrd"
	rm -rf "$I"
	echo "built $Q/vmlinuz $Q/initrd"
}

run() {
	OUT=$(cd "$1" && pwd); START=$2
	[ -f "$Q/initrd" ] || build
	printf '%s\n' "$START" > "$OUT/start.cmd"
	printf '%s\n' "${PANORAMA_SESSION_ENV:-}" > "$OUT/session.env"
	rm -f "$OUT/monitor.sock" "$OUT/console.log"
	timeout "${QEMU_TIMEOUT:-300}" nice -n 10 qemu-system-x86_64 -enable-kvm -m 2048 -smp 2 \
		-kernel "$Q/vmlinuz" -initrd "$Q/initrd" \
		-append "console=ttyS0 quiet loglevel=4 pano.init=$ROOT/tools/qemu-guest.sh pano.root=$ROOT" \
		-virtfs local,path=/,mount_tag=host,security_model=none,readonly=on \
		-virtfs local,path="$OUT",mount_tag=out,security_model=none \
		-device virtio-vga -device virtio-keyboard-pci -device virtio-tablet-pci \
		-display none -serial "file:$OUT/console.log" \
		-monitor "unix:$OUT/monitor.sock,server,nowait" -no-reboot ${QEMU_EXTRA:-}
}

case "$1" in
build) build ;;
run) shift; run "$@" ;;
*) sed -n '2,15p' "$0"; exit 1 ;;
esac
