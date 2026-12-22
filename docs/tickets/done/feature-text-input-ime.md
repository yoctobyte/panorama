# Text input (IME) for apps

Created: 2026-11-28
Ideas: -
Blocked-by: -
Owner: -
Summary: text-input-v3 and input-method-v2, so input methods work.

From TODO.md (smaller gaps).

## Log
- 2026-11-28 moved from TODO.md
- 2026-12-04 done: src/ime.c relays text-input-v3 <-> input-method-v2 (one input method at a time; text inputs follow the keyboard focus; keyboard grab gets keys after Panorama's own bindings; the IM's own virtual keyboard is not grabbed back). Candidate popups (input_popup_surface_v2) not drawn yet. tests/ime.sh: a test IM commits a line, foot types it into its shell.
