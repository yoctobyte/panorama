# Input method candidate popups

Created: 2026-12-04
Ideas: -
Blocked-by: -
Owner: -
Summary: Draw the input method's popup surfaces (input_popup_surface_v2, the candidate list) next to the text cursor; src/ime.c relays text but draws no popups yet.

Follow-up of feature-text-input-ime. Place the popup at the focused
text-input's cursor_rectangle (window coordinates through the tile's
scale), send text_input_rectangle, keep it on the screen.

## Log
- 2026-12-04 filed after the text-input/input-method relay
- 2026-12-04 done: ime.c keeps the input method's popup surfaces and draws them with the window whose text field has the focus, at the text cursor (cursor_rectangle when the app sends one, else the window corner) and the tile's scale; sends text_input_rectangle; frame callbacks for popups. Not kept inside the screen yet. tests/ime.sh: a magenta test popup shows up in the screenshot. Note: wlroots maps a popup only after the input method's first commit.
