# Theme edits on a network/shared filesystem are never noticed

Created: 2026-12-04
Ideas: 105
Blocked-by: -
Owner: -
Summary: Live theme reload uses inotify only; on 9p (QEMU share), NFS or sshfs an edited theme.yaml is never seen. Add a cheap mtime poll (every ~2 s) as a fallback.

Found in the QEMU console test of the merged theming work (2026-11-30):
with the theme in a folder shared from the host over 9p, replacing
theme.yaml during the session changed nothing. The same run with the
theme on the VM's RAM disk reloaded at once (win95 -> ubuntu, help app
repainted, same PID). A theme in an NFS or sshfs home would fail the same
way; a local disk (plexus) is fine.

Proposed fix (src/theme_live.c): keep inotify, and also stat() every file
in the theme chain every couple of seconds; reload when an mtime/size/inode
changes. Cheap, no new dependency. Asked the user 2026-11-30 ("want me to
add it?"); user 2026-12-04: "yes please".

Evidence: work/qemu/theme (9p, no reload), work/qemu/theme2 (RAM disk, reload ok).

## Log
- 2026-12-04 filed (finding from the 2026-11-30 session, which ended unrecorded)
- 2026-12-04 done: src/theme_live.c fingerprints every file in the theme chain (name, inode, size, mtime) every 2 s next to inotify; a change goes through the same 150 ms settle as an inotify event. PANORAMA_THEME_INOTIFY=0 turns inotify off for tests. tests/theme.sh: same-size in-place edit with inotify off is picked up; make check 63 ok. QEMU rerun with the theme on the 9p share (work/qemu/theme3): win95 -> ubuntu at the edit, help app keeps its PID.
