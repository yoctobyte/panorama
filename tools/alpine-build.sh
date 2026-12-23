#!/bin/sh
# Panorama for Alpine (musl), built on plexus in an Alpine chroot, for
# fordprefect's stock Alpine netboot (IDEAS 92). The test box runs from RAM:
# it only gets the runtime packages and this build, not a compiler.
#
#   tools/alpine-build.sh            chroot (once), deps, wlroots 0.20.2, Panorama
#   tools/alpine-build.sh shell      a shell in the chroot
# Output: work/alpine/out/ (panorama, helpers, panorama-session, the
# runtime package list RUNTIME). Needs sudo (chroot, mounts), or with
# ALPINE_ROOTLESS=1 bwrap instead (a user namespace; for build hosts
# without sudo). The minirootfs is fetched and checked unless
# ALPINE_MINIROOTFS names one.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$(readlink -f "$ROOT/work")
A=$W/alpine
R=$A/root
VER=3.24
MINI_SHA=cdaa38cb8de3537967ee5b6c9b6cd00cc962da2b018e6eea48696bb274923012
MINI=${ALPINE_MINIROOTFS:-$W/src/alpine-minirootfs-3.24.4-x86_64.tar.gz}
ROOTLESS=${ALPINE_ROOTLESS:-0}
[ "$ROOTLESS" = 1 ] && SUDO= || SUDO=sudo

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
bind() { $SUDO mkdir -p "$2"; $SUDO mount --bind "$1" "$2"; mounted="$2 $mounted"; }

setup() {
	"$ROOT/tools/ref-deps.sh" fetch   # idempotent: fetched, checked, patched once
	if [ ! -f "$R/etc/alpine-release" ]; then
		[ -f "$MINI" ] || curl -sSLf -o "$MINI" https://dl-cdn.alpinelinux.org/alpine/v$VER/releases/x86_64/$(basename "$MINI")
		[ -n "${ALPINE_MINIROOTFS:-}" ] || echo "$MINI_SHA  $MINI" | sha256sum -c --quiet
		$SUDO mkdir -p "$R"
		$SUDO tar -C "$R" -xzf "$MINI" 2>/dev/null || [ "$ROOTLESS" = 1 ]   # rootless: device nodes fail, harmless
		printf 'https://dl-cdn.alpinelinux.org/alpine/v%s/main\nhttps://dl-cdn.alpinelinux.org/alpine/v%s/community\n' "$VER" "$VER" |
			$SUDO tee "$R/etc/apk/repositories" >/dev/null
	fi
	$SUDO cp /etc/resolv.conf "$R/etc/resolv.conf"
	$SUDO mkdir -p "$A/out" "$A/build"; $SUDO chown "$(id -u):$(id -g)" "$A/out" "$A/build"
	[ "$ROOTLESS" = 1 ] && return
	bind /proc "$R/proc"; bind /dev "$R/dev"; bind /sys "$R/sys"
	bind "$ROOT" "$R/panorama"
	bind "$W/src" "$R/wsrc"
	bind "$A/build" "$R/build"
	bind "$A/out" "$R/out"
}

in_chroot() {
	if [ "$ROOTLESS" = 1 ]; then
		bwrap --bind "$R" / --proc /proc --dev /dev --uid 0 --gid 0 --unshare-user \
		  --bind "$ROOT" /panorama --bind "$W/src" /wsrc --bind "$A/build" /build --bind "$A/out" /out \
		  --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin /bin/sh -c "$1"
	else sudo chroot "$R" /bin/sh -c "$1"; fi
}

case "${1:-build}" in
shell) setup; in_chroot 'exec /bin/sh -l' ;;
build)
	setup
	in_chroot "apk add -q --no-progress $(echo $BUILD)" || [ "$ROOTLESS" = 1 ]   # rootless: busybox's trigger fails, harmless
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
	$SUDO chown -R "$(id -u):$(id -g)" "$A/build"
	ls -la "$A/out"
	;;
esac
