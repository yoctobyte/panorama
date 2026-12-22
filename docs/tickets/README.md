# Panorama tickets

The board of open work (user, 2026-11-28: "we need to craft ourselves a
ticket system, comparable to how pxx did it, since else we keep forgetting
things"). A small cousin of pxx's devdocs/progress. It replaces TODO.md.

- **IDEAS.md** stays the design log: every idea, numbered, with a verdict.
- **Tickets** are the work: one Markdown file each, citing idea numbers.
- **BOARD.md** is generated: `tools/tickets.sh board`. Never edit it.

## Status = folder

| Folder | Meaning |
| --- | --- |
| `backlog/` | Every new ticket goes here. Filing is free: no triage needed. |
| `working/` | Claimed: set `Owner:` in the same commit. |
| `blocked/` | Needs the user (a decision, a test with a human) or outside input. Say what. |
| `later/` | Real, but not now (the user said "later", or it waits on a bigger step). |
| `done/` | Finished: append the commit and the test to the log. |
| `rejected/` | Not doing it. Say why. |

`git mv` between folders is the only state change.

## Type = start of the file name

`feature-`, `bug-`, `test-` (seen working only by a human or a real
app), `chore-`, `decide-` (a question for the user; lives in `blocked/`
until answered).

## The file

```
# One line: what it is

Created: 2026-11-28
Ideas: 86, 88
Blocked-by: feature-clock-app
Owner: -
Summary: one sentence, for the board.

Body: what, why, the user's words where they matter, open points.

## Log
- 2026-11-28 filed: ...
```

- `Blocked-by:` other tickets' slugs (file names without `.md`), comma
  separated, or `-`. A ticket is **ready** when everything it names is in
  `done/`. **Unblocks** (how many wait on it) is computed, not written.
- No priority field. Order of work: what the user asks for first, else
  ready tickets that unblock the most.
- The log only grows. New work found mid-task: file a ticket, carry on.

## The tool

    tools/tickets.sh list [folder]   one line per ticket
    tools/tickets.sh ready           ready backlog tickets, most unblocking first
    tools/tickets.sh find WORDS      tickets that mention all the words (look before filing)
    tools/tickets.sh board           write BOARD.md
    tools/tickets.sh check           missing fields, unknown slugs, stale BOARD.md

`make check` runs `tools/tickets.sh check`.
