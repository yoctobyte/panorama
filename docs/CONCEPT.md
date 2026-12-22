# Panorama: the concept, draft 2 (2026-11-27)

Made from the idea log (IDEAS.md; the numbers point there). It changes
each round: the user says what they like and what not, and the next
draft follows. Ideas marked **?** are proposals that haven't been
judged yet.

Mock-up 1 (2026-11-27): the user is happy with it; what it shows is in.
Changed since draft 1: the grid is one layout mode, not the whole model
(48); live thumbnails are in (10); the edge categories are in (40); the
scenes wait for the mock-up (22).

## In one paragraph

A desktop for a 4K screen where every running app stays visible. You
work fullscreen and undistracted (36), or see everything side by side
(2), or anything in between: one app large with the others small around
it (4, 7). How windows are placed is a **mode** (48): the grid, where
windows grow and shrink in steps and the desktop finds the layout
(8, 9, 16), or free, sized and overlapping like any desktop today. Bars
appear only at the edge you reach for (36-38).

## Layout modes

- **Grid** (9): the screen is an N x N grid (N 1..5) whose cells have
  the screen's shape (6). A window covers a square block of cells, so it
  is always a small copy of the screen.
- **Free** (48): windows at any size and place, overlapping, like
  GNOME, Windows or macOS.
- Both are only placement. Scaled live windows, the edge bars, promote
  and the overview work in every mode (50?). Switching modes is live,
  and each mode remembers where its windows were (49?).
- More modes can come later (other desktops' habits, tiling WMs): the
  engine is built for modes, not for the grid.

## Live thumbnails: always full size, rescaled (10, 51-53)

Every app draws at full size, the whole 4K screen (3840x2160), all the
time (51). Panorama shows that picture scaled to whatever room the
window has, on the GPU. A small tile is the app itself, live and
smaller. Nothing reflows, and a window that is promoted is sharp at
once.

**What it costs (52)**, per app at 4K with 8-bit RGBA:
- One buffer is 3840 x 2160 x 4 bytes = 33 MB. Apps keep 2 or 3 buffers
  (double or triple buffering), so 66 to 100 MB.
- A full 5x5 grid, 25 apps: about 1.7 to 2.5 GB of GPU memory.
- The GTX 1660 Super has 6 GB, so it fits, alongside the apps' own
  textures (a browser can use hundreds of MB by itself).
- 10-bit or HDR buffers cost up to twice that.
- Memory is the cheap part. An app that redraws (a video, an animation)
  draws at 4K even in a small tile, so the GPU time it takes is that of
  a fullscreen app. Idle apps cost nothing.

**The option (53)**, globally and per window, one of:
- **full**: the default with a GPU; rendered at 4K and rescaled.
- **tile**: told its real tile size; less memory and GPU time, but the
  layout reflows when it grows.
- **snapshot** (56): no live tile at all. The tile shows the last frame
  from when the window was big, and the app sleeps meanwhile: it isn't
  asked to draw (57?). One small copy per app, about 1.3 MB (59?). The
  default without a GPU (60?).
- Perhaps **slow** (58?): live at 1-5 fps.
- Perhaps **auto**: full, until memory or GPU time runs short; then the
  least recently used step down (slow, then snapshot).

Shrinking 4K into a small tile needs a good filter, or text shimmers
(54?).

## What you see

- **Scenes** (18, 22), numbered coarse to fine (61):
  1. Fullscreen: one window, nothing else.
  2. Focus: one big (4x4 of 5x5), the rest as miniatures around it.
  3. Focus with children: one big (3x3), its children around it (23):
     the marked ones, else all others, as many as fit.
  4. Selected: a few windows grown.
  5. Overview: everything small.
  Keys: **Super+1..5** (63). Super belongs to the desktop, so nothing
  clashes with apps or console switching. (The mock-up uses plain 1..5:
  GNOME keeps Super for itself.)
- **The status tile**: a cell with the time and system info, there when
  there's room (3, 24?).
- **Edges** (37, 40): hidden until the pointer rests at the edge (96); a
  circle with the pointer shows them all (38).
  - North: none (95): the top edge is for moving and maximizing windows;
    perhaps later a thin line with small things (time, alarms).
  - South: favourites, to launch.
  - East: system.
  - West: files above, running apps below (95).

## What you do

- Grid mode: grow, shrink, fullscreen and hide are the only sizes
  (16, 19?); a dragged window snaps to the grid and the others make room
  (8, 25?).
- Free mode: drag and resize as usual.
- In both: pick a window to bring it forward, and the old focus steps
  down (30?). One key for the overview and back (31?), one to swap with
  the previous app (32?).

## Questions for this round

1. The default for 53: full for every app, or auto? And should a
   snapshot tile show that it is one (59)?
2. Free mode (49, 50): should it get the extras (scaled windows, promote,
   overview), or behave exactly like a classic desktop?
3. Mode per screen, or per scene (49)? For example, Overview always grid,
   and Focus free.
4. F11 (or Super+F11) as "full full-screen", without even the edge
   bars (64)?

## How we try it

A throwaway **mock-up**, independent of Panorama's code: coloured
rectangles (or screenshots of real apps) on a 4K canvas, with the grid
and free modes, the size steps, drag and drop, the scenes and the edge
bars, to click through and feel. Each round:
- try it;
- mark ideas in, out or later;
- write the next draft.
