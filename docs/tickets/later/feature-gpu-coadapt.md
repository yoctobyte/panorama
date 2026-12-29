# Co-adapt with the GPU

Created: 2026-11-29
Ideas: 108
Blocked-by: -
Owner: -
Summary: Share GPU memory with GNOME and the AI services: Panorama can give memory back (one app in front, the rest as snapshots) and take what is free.

User: "we need to learn to co-adapt with gpu. about all, gnome also happily takes half or a whole gigabyte out of the gpu. i think that's fair game and our strength is that we can actually be very flexible (only one forground app). but that's likely for later, don't worry the gpu too much for now, typically it should have space for some framebuffers".

Building blocks there already: snapshot tiles (56), the render budget (budget.c), CPU fallback when no buffer (70), status 3 when nothing lights.

## Log
- 2026-11-29 filed for later
- 2026-12-29 owner: plexus is not a test target; the target is real hardware with Panorama as the only window manager. The locker and the GPU questions are for later development steps; now: polish, use as is (experimental desktop, hopefully stable).
