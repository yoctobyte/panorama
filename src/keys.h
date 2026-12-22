/* Panorama's keys: one table for the compositor's help tile and the help
 * app (panorama-help). Each key goes with the modifier (Super, or Alt
 * nested: $PANORAMA_MODKEY tells the apps). */
#ifndef PANO_KEYS_H
#define PANO_KEYS_H

static const char *const pano_keys[][2] = {
	{ "1 .. 5", "Scenes: full, focus, children, selected, overview" },
	{ "Space", "Search: apps, windows, files, sums, > commands, ? how do I" },
	{ "Shift+Space", "Next keyboard layout" },
	{ "Alt+S", "Screen reader (Orca) on / off" },
	{ "Tab", "Overview and back" },
	{ "P  /  `", "Swap with the previous app (held: further back)" },
	{ "Enter  /  click", "Swap into the big picture" },
	{ "=  /  -  /  wheel", "Grow / shrink" },
	{ "F", "Full screen" },
	{ "drag", "Move; drop on the big one to swap" },
	{ "arrows", "Move one cell" },
	{ "[  ]  \\", "Grid smaller / larger / automatic" },
	{ "C", "Big block centred / top-left" },
	{ "S  /  K", "Mark selected (4) / child (3)" },
	{ "G  /  A", "Layout: grid-free / auto" },
	{ "M  /  Shift+M", "Render mode: this app / default" },
	{ "B", "All edge bars (or a circle); then arrows, Enter" },
	{ "T  /  Q", "New terminal / close app (Shift: kill)" },
	{ "H  /  I  /  ,", "Help / monitor / settings" },
	{ "N  /  Y", "Tiles: notifications / tray" },
	{ "O", "App to the next screen (or drag it there)" },
	{ "U", "Update: the new build, same layout (apps restart)" },
	{ "L", "Lock the screen (a locker: swaylock, gtklock)" },
	{ "F1..F4", "Window sets, when on (Shift: send there)" },
};
#define PANO_NKEYS ((int)(sizeof(pano_keys) / sizeof(pano_keys[0])))

/* without the modifier */
static const char *const pano_mouse[][2] = {
	{ "Click a tile", "Focus it; a smaller one swaps into the big picture" },
	{ "Right click a tile", "Its menu: to front, duplicate, full screen, close" },
	{ "Pointer to an edge", "Edge bars: running, launch, system, files" },
	{ "Ctrl+Alt+T", "A terminal, always" },
	{ "Ctrl+Alt+Backspace", "End Panorama" },
};
#define PANO_NMOUSE ((int)(sizeof(pano_mouse) / sizeof(pano_mouse[0])))

#endif
