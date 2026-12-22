#!/bin/sh
# onsite.sh WORKDIR [DESTDIR]: build panorama-x11 (Panorama's grid as an X
# window manager) from its recipe with only pxx, a POSIX shell and
# toybox-level tools (xzcat from the xz recipe, tar, sha256sum, cp, mkdir).
# No gcc, make, python or autoconf: what those made on the build host came
# with the recipe (record.sh).
#
#   DL=/sources PXX=pxx sh /iso/recipe/panorama-x11/onsite.sh /tmp/px11 [/mnt/target]
#
# DL: the directory with the tarballs in sources.list. PXX: the compiler
# (default `pxx`). JOBS: parallel compiles (default 2). RECIPE: the recipe
# directory (default: this script's). With DESTDIR, installs
# DESTDIR/usr/bin/panorama-x11 and the licences under
# DESTDIR/usr/share/licenses/panorama-x11. Exit status 0 only if every unit
# compiled and the program links.
set -eu
R=${RECIPE:-$(cd "$(dirname "$0")" && pwd)}
DL=${DL:?set DL to the directory with the source tarballs}
PXX=${PXX:-pxx}
JOBS=${JOBS:-2}
WORK=${1:?usage: onsite.sh WORKDIR [DESTDIR]}
DEST=${2:-}
mkdir -p "$WORK" && WORK=$(cd "$WORK" && pwd)
S=$WORK/src
mkdir -p "$S" "$WORK/obj" "$WORK/include"

while read -r name sum tree; do
  echo "$sum  $DL/$name" | sha256sum -c - > /dev/null || { echo "onsite: $name: checksum mismatch" >&2; exit 1; }
  mkdir -p "$S/$tree"
  xzcat "$DL/$name" | tar -xf - -C "$S/$tree" --strip-components=1
done < "$R/sources.list"
tar -xf "$R/gen.tar" -C "$S"
tar -xf "$R/panorama-src.tar" -C "$S"
while read -r dest src; do
  mkdir -p "$WORK/include/${dest%/*}"
  cp "$S/$src" "$WORK/include/$dest"
done < "$R/headers"

# compile: JOBS at a time, --threadsafe (libxcb takes a pthread lock, as
# gcc's build links -lpthread); a failed unit leaves OBJ.fail beside its log
i=0
while read -r obj dir src flags; do
  o=$WORK/obj/$obj
  mkdir -p "${o%/*}"
  (
    cd "$S/$dir"
    # shellcheck disable=SC2086 -- flags are words by design
    eval "\"\$PXX\" --emit-obj --function-sections --shared-runtime --threadsafe -I\"\$WORK/include\" $flags \"\$src\" \"\$o\"" \
      > "$o.log" 2>&1 || : > "$o.fail"
  ) &
  i=$((i + 1))
  if [ "$i" -ge "$JOBS" ]; then wait; i=0; fi
done < "$R/units"
wait
bad=0
while read -r obj rest; do
  [ -e "$WORK/obj/$obj.fail" ] || continue
  echo "onsite: FAILED $obj: $(grep -m1 error "$WORK/obj/$obj.log" || tail -1 "$WORK/obj/$obj.log")" >&2
  bad=$((bad + 1))
done < "$R/units"
[ "$bad" = 0 ] || { echo "onsite: $bad units failed" >&2; exit 1; }

objs=
while read -r obj rest; do objs="$objs $WORK/obj/$obj"; done < "$R/units"
# shellcheck disable=SC2086
"$PXX" --link -o "$WORK/panorama-x11" $objs > "$WORK/link.log" 2>&1 || { tail -5 "$WORK/link.log" >&2; exit 1; }
echo "onsite: $WORK/panorama-x11"

if [ -n "$DEST" ]; then
  mkdir -p "$DEST/usr/bin" "$DEST/usr/share/licenses/panorama-x11"
  cp "$WORK/panorama-x11" "$DEST/usr/bin/panorama-x11"
  cp "$R"/COPYING.* "$R/RECIPE" "$DEST/usr/share/licenses/panorama-x11/"
  echo "onsite: installed $DEST/usr/bin/panorama-x11"
fi
