# QEMU check: foot gone before the MOD+T snapshot (1 run in 3)

Created: 2026-12-04
Ideas: -
Blocked-by: -
Owner: -
Summary: In tools/qemu-check.sh case 2 the snapshot 4 s after MOD+T once listed only the clock and help, no foot (the run before and after: foot there). The guest log has no error from foot itself. Suspects: the touch tap 2 s after MOD+T (case 5) landing while foot maps, or foot slow to start in the VM. Next time: screendump before the tap, and log window map/unmap in the guest.

## Log
- 2026-12-04 seen once in three runs right after feature-touch landed; not reproduced on the rerun
- 2026-12-04 the likely cause: foot's first start in a fresh VM is slow (font cache) and the snapshot came at a fixed 4 s. The guest now polls up to 30 s and records how long foot took (foot-wait), and a screendump is taken before the touch tap. Next run: 7/7, foot at once. If it recurs, foot-wait and before-tap.ppm say whether foot was slow or gone.
