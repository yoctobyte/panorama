# Decide: where NNT's Win32 windows live

Created: 2026-12-07
Ideas: 114
Blocked-by: -
Owner: user
Summary: Win32 apps place windows in absolute screen coordinates. Either one grid tile becomes an "NNT desktop" (its own coordinates, Win32 rules inside, the rest of Panorama unchanged; default, built first) or NNT windows float on the whole screen (truer to Windows, but they then fight the grid).

## Log
- 2026-12-07 filed with feature-nnt-windows.
- 2026-12-07 owner: "this. totally depends on desktop behaviour. by default windows can misbehave any way they want. this is chapter panorama / window manager optimization, and shouldn't be our problem but yes, if panorama is active, communicate such details." Decided: NNT's windows float where they ask (as built in step 1); NNT does not special-case Panorama. Any smarter placement (an NNT desktop tile, fitting Win32 windows into the grid) is Panorama's own window-manager work, later and optional. When Panorama runs, it tells NNT what it needs (work area, screens, its state socket), by standard means where they exist.
