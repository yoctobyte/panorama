# Theming: themes as files

Created: 2026-11-29
Ideas: 105
Blocked-by: -
Owner: -
Summary: Groundwork and themed shell/app surfaces built; refined Win95/Ubuntu, merged to main 2026-11-30. Skins, frames, fonts, artwork, toolkit integration and remaining layout metrics have follow-up tickets; docs/theming/PROGRESS.md records validation.

User: "a sis agent put on the artistic job. mimic ubuntu+gnome ui, mimic windows 95, etc. but for that we need some abstractions."

The plan: docs/THEMING.md. The sister agent starts after step 4 (gallery, theme-check, live reload).

## Log
- 2026-11-29 filed
- 2026-11-29 groundwork built: theme.c (YAML subset, schema, ~500 widget keys), canvas, widget.c, theme_live.c (live reload), gallery + tools/theme-shot, panorama-theme, frame policy; window menu on widgets; test themes win95, ubuntu. Owner: "only ground work. let sis fill in the rest".
- 2026-11-29 `theming`: shell/app widget bodies, pixel canvas, live theme generations, rounded gradients, scrollbar bevels/bounds and preset refinements. Owner's platonic theme rule recorded as IDEAS 109; remaining features stay declared as wishes.
- 2026-11-30 reviewed (build, `make check` 62 ok, default look pixel-identical main vs theming apart from caret/monitor numbers, both themes rendered) and merged to main as a fast-forward (d32b960), pushed, installed on plexus. QEMU console run (virtio-gpu, pixman): win95 desktop/bars/settings/search draw; live switch to ubuntu by atomic save works, help app repaints with the same PID. Finding: no reload over 9p -> bug-theme-reload-netfs. Captures: work/qemu/theme, work/qemu/theme2.
