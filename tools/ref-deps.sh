#!/bin/sh
# Reference build (gcc, the labelled oracle) of Panorama's upstream deps.
# Fetches the pinned sources (deps/pins), checks sha256, builds static
# into work/ref/prefix (`fetch`: only fetch, check and patch the sources). meson comes from a venv in work/tools (build-time only).
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
W=$(readlink -f "$ROOT/work")
mkdir -p "$W/src" "$W/tools" "$W/ref"
[ -x "$W/tools/venv/bin/meson" ] || { python3 -m venv "$W/tools/venv"; "$W/tools/venv/bin/pip" -q install meson; }
MESON="$W/tools/venv/bin/meson"

# Every pin is fetched, checked and unpacked (tar.gz, .xz or .bz2); a
# marker file says it was unpacked, since some unpack under another name.
grep -v '^#' "$ROOT/deps/pins" | while read -r name ver url sha; do
  [ -n "$name" ] || continue
  arc="$W/src/$name-$ver.tar.${url##*.tar.}"
  [ -f "$arc" ] || curl -sSLf -o "$arc" "$url"
  case $sha in
  tar:*) case $(head -c2 "$arc" | od -An -tx1 | tr -d ' \n') in
         1f8b) un="gzip -dc" ;; 425a) un="bzip2 -dc" ;; fd37) un="xz -dc" ;; *) un=cat ;; esac
         [ "$($un "$arc" | sha256sum | cut -d' ' -f1)" = "${sha#tar:}" ] || { echo "$arc: tar checksum FAILED" >&2; exit 1; } ;;
  *) echo "$sha  $arc" | sha256sum -c --quiet ;;
  esac
  [ -f "$W/src/.$name-$ver.unpacked" ] || { tar -C "$W/src" -xf "$arc" && touch "$W/src/.$name-$ver.unpacked"; }
done

# Our patches to pinned sources (deps/patches/<name>-<ver>-*.patch, made
# with diff -ru from the unpacked tree): each applied once, with a marker.
for pf in "$ROOT"/deps/patches/*.patch; do
  [ -f "$pf" ] || continue
  base=$(basename "$pf" .patch)
  src=""
  for d in "$W"/src/*/; do case "$base" in "$(basename "$d")"-*) src=$d ;; esac; done
  [ -n "$src" ] || { echo "no source for $pf" >&2; exit 1; }
  [ -f "$W/src/.$base.patched" ] || { patch -s -d "$src" -p1 < "$pf" && touch "$W/src/.$base.patched"; }
done

# tools/ref-deps.sh fetch: only the sources (for tools/alpine-build.sh)
[ "${1:-}" != fetch ] || exit 0

# wlroots: nested (wayland), X11, DRM + libinput (own console, through a
# logind session) and headless backends, Xwayland, GLES2 + pixman
# renderers. No Vulkan yet. The system -dev packages it needs are listed in
# BUILD.md; Xwayland itself is a runtime program, not linked.
B="$W/ref/build-wlroots"
OPTS="-Dbuildtype=debugoptimized -Ddefault_library=static -Dexamples=false
  -Dxwayland=enabled -Dbackends=drm,libinput,x11 -Dsession=enabled -Drenderers=gles2
  -Dallocators=gbm,udmabuf -Dcolor-management=disabled -Dlibliftoff=disabled"
if [ -d "$B" ]; then "$MESON" configure "$B" $OPTS >/dev/null
else "$MESON" setup "$B" "$W/src/wlroots-0.20.2" --prefix="$W/ref/prefix" $OPTS
fi
ninja -C "$B" install >/dev/null
echo "wlroots reference build: $W/ref/prefix"
