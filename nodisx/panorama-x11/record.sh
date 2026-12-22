#!/bin/sh
# record.sh: write the panorama-x11 recipe that onsite.sh replays on the
# target (Nodisx's from-source userland: pxx's C library, no gcc).
#
# panorama-x11 is Panorama's grid as the window manager of a plain X server
# (src/x11wm.c, src/layout.c). It needs libxcb with its core protocol only,
# libXau, xcb-util-wm (xcb-icccm, xcb-ewmh) and xorgproto's headers; this
# recipe builds all of them into the one program, at the versions pxx's
# Path B pins (../sources.lock).
#
# HOST SIDE, the only step that needs gcc, python3 and make. Each library's
# configure and one verbose make run here ONCE; what they decided travels in
# the recipe, PRE-GENERATED:
#   units        one line per object: obj, directory, source, its -D/-I flags
#                (../lib/units-from-make.sh from each make log, plus
#                panorama-x11's own two units); obj and dir relative to the
#                on-site source tree, one subdirectory per tarball
#   headers      the headers the libraries install, as "dest source": dest
#                under include/, source a file of an unpacked tarball, or
#                gen/... (made here)
#   gen.tar      what the hosts' tools made: each configure's config.h,
#                xorgproto's and libXau's generated headers, and libxcb's
#                protocol code (xproto.c, bigreq.c, xc_misc.c and headers,
#                made by xcb-proto's python generator from its XML)
#   sources.list the tarballs (name sha256 tree), in unpack order
#   panorama-src.tar  panorama-x11's three files, from this checkout
# libxcb's extensions are all disabled: panorama-x11 uses the core protocol.
# configure's compiler questions are gcc's; none of these libraries asks
# one pxx answers differently (no intrinsics, no assembler).
#
#   NODISX_WORK=/data/tmp/nodisx nodisx/panorama-x11/record.sh
set -eu
T=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$T/../.." && pwd)
W=${NODISX_WORK:?set NODISX_WORK to a work directory}
mkdir -p "$W" && W=$(cd "$W" && pwd -P)
"$T/../fetch.sh" xorgproto libXau xcb-proto libxcb xcb-util-wm > /dev/null
REF=$W/px11-ref          # the gcc trees (test.sh builds the reference from them)
ST=$W/px11-stage         # their install prefix (host only)
R=$W/recipe/panorama-x11
rm -rf "$REF" "$ST" "$R" "$W/px11-gen"
mkdir -p "$REF" "$ST" "$R"
J=${JOBS:-3}
# only what this recipe built: no package of the build host leaks in
export PKG_CONFIG_LIBDIR="$ST/lib/pkgconfig:$ST/share/pkgconfig" PKG_CONFIG_PATH=
cfg() { ./configure --prefix="$ST" --disable-shared --enable-static "$@" > "$W/px11-$t-configure.log" 2>&1; }

: > "$R/sources.list"
for t in xorgproto libXau xcb-proto libxcb xcb-util-wm; do
  f=$(grep "^$t-[0-9]" "$T/../sources.lock" | cut -d' ' -f1)
  sum=$(grep "^$t-[0-9]" "$T/../sources.lock" | cut -d' ' -f2)
  echo "$f $sum $t" >> "$R/sources.list"
  mkdir -p "$REF/$t"
  xz -dc "$W/dl/$f" | tar -xf - -C "$REF/$t" --strip-components=1
  cd "$REF/$t"
  case $t in
    xorgproto|xcb-proto)
      ./configure --prefix="$ST" > "$W/px11-$t-configure.log" 2>&1
      make install > "$W/px11-$t-build.log" 2>&1 ;;
    libXau)
      cfg; make -j"$J" V=1 > "$W/px11-$t-build.log" 2>&1; make install > /dev/null 2>&1 ;;
    libxcb)
      cfg $(./configure --help | awk '/^  --enable-[a-z0-9]+ /{ sub("--enable-", "--disable-", $1); print $1 }') \
        --disable-devel-docs --without-doxygen --without-launchd
      make -j"$J" V=1 > "$W/px11-$t-build.log" 2>&1; make install > /dev/null 2>&1 ;;
    xcb-util-wm)
      cfg; make -j"$J" V=1 > "$W/px11-$t-build.log" 2>&1; make install > /dev/null 2>&1 ;;
  esac
done
[ -f "$ST/lib/libxcb-ewmh.a" ] || { echo "record: the gcc build made no libxcb-ewmh.a" >&2; exit 1; }

# units, per tree, with the tree's directory in front of dir and obj
: > "$R/units"
for t in libXau libxcb xcb-util-wm; do
  sh "$T/../lib/units-from-make.sh" "$REF/$t" "$W/px11-$t-build.log" \
    | awk -v t="$t" -v st="-I$ST/include" '/^%%$/ { exit }
        { $1 = t "/" $1; $2 = ($2 == ".") ? t : t "/" $2; out = ""
          for (i = 1; i <= NF; i++) if ($i != st) out = out (i > 1 ? " " : "") $i   # the host stage: onsite has its own include/
          print out }' >> "$R/units"
done
# panorama-x11 itself (as the Makefile builds it, HELPER_CFLAGS less -O2/-g)
mkdir -p "$REF/panorama/src"
cp "$ROOT/src/x11wm.c" "$ROOT/src/layout.c" "$ROOT/src/layout.h" "$REF/panorama/src/"
echo "panorama/src/x11wm.o panorama/src x11wm.c -D_DEFAULT_SOURCE -I." >> "$R/units"
echo "panorama/src/layout.o panorama/src layout.c -D_DEFAULT_SOURCE -I." >> "$R/units"

# headers: what the stage's include/ holds, found in a tarball or else generated
mkdir -p "$W/px11-gen"
: > "$R/headers"
(cd "$ST/include" && find . -name '*.h' | sed 's|^\./||' | sort) | while read -r h; do
  src=
  for t in xorgproto libXau libxcb xcb-util-wm; do
    for c in "$REF/$t/include/$h" "$REF/$t/$h" "$REF/$t/src/$(basename "$h")" "$REF/$t/icccm/$(basename "$h")" "$REF/$t/ewmh/$(basename "$h")"; do
      if [ -f "$c" ] && cmp -s "$c" "$ST/include/$h"; then
        # a file of the tarball, not one the build made
        rel=${c#"$REF/"}
        if xz -dc "$W/dl/$(grep "^$t-[0-9]" "$T/../sources.lock" | cut -d' ' -f1)" | tar -tf - | sed 's|^[^/]*/||' | grep -qx "${rel#"$t/"}"; then src=$rel; break 2; fi
      fi
    done
  done
  if [ -z "$src" ]; then
    mkdir -p "$W/px11-gen/gen/include/$(dirname "$h")"
    cp "$ST/include/$h" "$W/px11-gen/gen/include/$h"
    src=gen/include/$h
  fi
  echo "$h $src" >> "$R/headers"
done
# generated sources and config headers the units name: whatever a unit's
# source or its directory's config.h is that the tarball does not carry
while read -r obj dir src flags; do
  t=${dir%%/*}
  [ "$t" = panorama ] && continue
  tb=$(grep "^$t-[0-9]" "$T/../sources.lock" | cut -d' ' -f1)
  for f in "$dir/$src" "$t/config.h" $(cd "$REF/$dir" && ls ./*.h 2>/dev/null | sed "s|^\./|$dir/|"); do
    [ -f "$REF/$f" ] || continue
    xz -dc "$W/dl/$tb" | tar -tf - | sed 's|^[^/]*/||' | grep -qx "${f#"$t/"}" && continue
    mkdir -p "$W/px11-gen/$(dirname "$f")"
    cp "$REF/$f" "$W/px11-gen/$f"
  done
done < "$R/units"
(cd "$W/px11-gen" && tar -cf "$R/gen.tar" .)
# panorama-x11's own source, from this checkout (RECIPE names the commit)
(cd "$REF" && tar -cf "$R/panorama-src.tar" panorama)
cp "$T/onsite.sh" "$R/onsite.sh"
for t in libXau libxcb xcb-util-wm; do cp "$REF/$t/COPYING" "$R/COPYING.$t"; done
cp "$REF/xorgproto/COPYING-x11proto" "$R/COPYING.xorgproto" 2>/dev/null || cat "$REF"/xorgproto/COPYING-* > "$R/COPYING.xorgproto"
cp "$ROOT/LICENSE" "$R/COPYING.panorama" 2>/dev/null || :
{ echo "panorama $(git -C "$ROOT" rev-parse HEAD)"; echo "licences: X11/MIT (libxcb, libXau, xcb-util-wm, xorgproto); panorama: see COPYING.panorama"; } > "$R/RECIPE"
echo "recipe: $R ($(wc -l < "$R/units") units, $(wc -l < "$R/headers") headers, $(tar -tf "$R/gen.tar" | grep -c '[^/]$') generated files)"
