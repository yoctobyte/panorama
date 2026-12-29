# Decide: several big blocks at once

Created: 2026-12-04
Ideas: 12, 15
Blocked-by: -
Owner: user
Summary: Should the grid allow two (or more) big blocks at once, e.g. two 2x2 in a 4x4 (12)? And for too many apps, is the shared cell (68) enough or a "+n" stack (15)?

Today: one big block; scene 4 (selected) shows the marked windows at 2x2
each, and a full grid shares cells in quarters (68), which answers most of
15. Choices: 1 leave it; 2 allow k x k blocks for every marked window in
the plain grid; 3 a "+n" stack cell besides the quarters.

## Log
- 2026-12-04 filed from IDEAS 12 and 15 (open questions, never ticketed)
- 2026-12-04 ready as a setting (poke: the owner's answer a config change): big_blocks = one (today, default) | marked (choice 2: in the grid layout marked windows, MOD+S, grow and shrink together; auto layout keeps one front block). Choice 3 (a "+n" stack) not built: shared cells (68) cover it for now. tests/decide.sh.
- 2026-12-29 owner: needs user testing and feedback; later.
