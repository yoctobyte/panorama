#!/bin/sh
# Panorama for Alpine (musl), built on plexus in an Alpine chroot, for
# fordprefect's stock Alpine netboot (IDEAS 92). The test box runs from RAM:
# it only gets the runtime packages and this build, not a compiler.
#
#   tools/alpine-build.sh            chroot (once), deps, wlroots 0.20.2, Panorama
#   tools/alpine-build.sh shell      a shell in the chroot
# Output: work/alpine/out/ (panorama, helpers, panorama-session, the
# runtime package list RUNTIME). Needs sudo (chroot, mounts).
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$(readlink -f "$ROOT/work")
A=$W/alpine
R=$A/root
VER=3.24
MINI=${ALPINE_MINIROOTFS:?set ALPINE_MINIROOTFS to an alpine-minirootfs-3.24.4-x86_64.tar.gz}

# build and runtime packages; RUNTIME goes to the test box
BUILD="build-base linux-headers meson samurai pkgconf git
  wayland-dev wayland-protocols libdrm-dev mesa-dev libinput-dev libxkbcommon-dev
  pixman-dev libseat-dev eudev-dev libdisplay-info-dev hwdata-dev libxcb-dev
  xcb-util-wm-dev xcb-util-renderutil-dev xwayland-dev freetype-dev libpng-dev"
# programs and data; the libraries come from the binaries themselves (ldd)
PROGRAMS="eudev seatd mesa-dri-gallium xkeyboard-config xwayland foot font-noto grim wtype
  netcat-openbsd procps"   # firmware: in the netboot's modloop already

mounted=""
umount_all() { for m in $mounted; do sudo umount -l "$m" 2>/dev/null || true; done; }
trap umount_all EXIT
bind() { sudo mkdir -p "$2"; sudo mount --bind "$1" "$2"; mounted="$2 $mounted"; }

setup() {
	if [ ! -f "$R/etc/alpine-release" ]; then
		sudo mkdir -p "$R"
		sudo tar -C "$R" -xzf "$MINI"
		printf 'https://dl-cdn.alpinelinux.org/alpine/v%s/main\nhttps://dl-cdn.alpinelinux.org/alpine/v%s/community\n' "$VER" "$VER" |
			sudo tee "$R/etc/apk/repositories" >/dev/null
	fi
	sudo cp /etc/resolv.conf "$R/etc/resolv.conf"
	bind /proc "$R/proc"; bind /dev "$R/dev"; bind /sys "$R/sys"
	bind "$ROOT" "$R/panorama"
	bind "$W/src" "$R/wsrc"
	sudo mkdir -p "$A/out" "$A/build"; sudo chown "$(id -u):$(id -g)" "$A/out" "$A/build"
	bind "$A/build" "$R/build"
	bind "$A/out" "$R/out"
}

in_chroot() { sudo chroot "$R" /bin/sh -c "$1"; }

case "${1:-build}" in
shell) setup; sudo chroot "$R" /bin/sh -l ;;
build)
	setup
	in_chroot "apk add -q --no-progress $(echo $BUILD)"
	in_chroot "set -e
		B=/build/wlroots
		OPTS='-Dbuildtype=debugoptimized -Ddefault_library=static -Dexamples=false
		  -Dxwayland=enabled -Dbackends=drm,libinput,x11 -Dsession=enabled -Drenderers=gles2
		  -Dallocators=gbm,udmabuf -Dcolor-management=disabled -Dlibliftoff=disabled'
		[ -d \$B ] || meson setup \$B /wsrc/wlroots-0.20.2 --prefix=/build/prefix --libdir=lib \$OPTS >/dev/null
		ninja -C \$B install >/dev/null
		cd /panorama
		make -s WORK=/build OUT=/build/panorama REF=/build/prefix \
		  NANOSVG=\$(ls -d /wsrc/nanosvg-*/src) \
		  PKGCONF='PKG_CONFIG_PATH=/build/prefix/lib/pkgconfig pkg-config'
		cp /build/panorama/panorama* /out/
		cp /panorama/tools/panorama-session /out/"
	libs=$(in_chroot 'for f in /out/panorama*; do ldd $f 2>/dev/null; done | awk "/=>/{print \$3}" | sort -u |
		xargs -r apk info -q --who-owns 2>/dev/null | sed "s/.* owned by //; s/-[0-9].*//" | sort -u | tr "\n" " "')
	echo $PROGRAMS $libs > "$A/out/RUNTIME"
	sudo chown -R "$(id -u):$(id -g)" "$A/build"
	ls -la "$A/out"
	;;
esac
