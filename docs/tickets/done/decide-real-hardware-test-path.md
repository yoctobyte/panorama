# How to test on real hardware, risk-free

Created: 2026-11-29
Ideas: 91, 92
Blocked-by: -
Owner: -
Summary: Where the console/GPU tests run: a VM, fordprefect (spare PC, AMD GPU), a live ISO image, or plexus's own spare VT.

User 2026-11-29: "i log out gnome desktop, log into panorama. would could
likely set this up, but it's also risky, sortof. after all, i don't want to
loose my desktop. plus, applications still have to restart (apart our
tmux's maybe).. another way is to include it in the live ISO project, then we
can just test it on an other test host, risk-free".

Proposal (Claude): 1. a VM (DRM/KMS, seat, libinput, automated);
2. fordprefect over ssh (real AMD GPU, nothing to lose, real GPU resets);
3. a Panorama entry in the live ISO's image (via the ISO session); plexus's spare VT
last, and logging out of GNOME never.

## Log
- 2026-11-29 filed: the user's question; waiting on their pick
- 2026-11-29 user: "i like your options. so yes, you can test under qemu. also, yet another option is, on borg, we have a virtualbox session installed, that we also used to debug the live ISO project. about booting and the live ISO project, that's all works but userland is limited, we never tried a bunch of X applications like editor etc yet. but, your last option i actually like best - it's own spare VT. and dont worry the AI broker or an image service. we can disable those. an image service is temporary anyways and the AI broker runs on other hosts now."
- 2026-11-29 decided: main = plexus's spare VT with the real GPU (the local AI services stopped for the test); before each: automated runs in QEMU (test-qemu-console); borg's VirtualBox as a second VM if needed; the live ISO project later (its userland lacks X apps so far).
