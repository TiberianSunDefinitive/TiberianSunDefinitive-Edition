# Group move preview and formation

Owner request (2026-12-03): "Explore way to 'project forward' (see where they would land as a group) units if you
click-hold during a move order." Plan and the owner's answers: `docs/_triage/plan-move-preview.md`. Engine code:
`code/groupmove.h` (where each unit goes), `code/moveprev.h` / `moveprev.cpp` (input, ghosts, bench keys).

## Gesture

- Press the order button on open ground with two or more own units selected: the left button in the classic click
  scheme (or with an order mode such as attack-move latched), the right button in the modern scheme. Not while a
  placement or targeting mode is up, not on an object (attack, enter, capture), not in a tunnel tube.
- Hold for `MovePreview::HOLD_MS` = 300 ms. A drag before then does what it does today (band box in classic, coast
  scroll in modern) and no preview shows.
- Once shown, moving the pointer moves the preview to the cell under it; there is no band box and no scroll.
  The plan is worked out again when the cell changes and every `REPLAN_MS` = 250 ms (units move).
- Release: the shown orders are sent (`MovePreview::Take_Shown_Plan`) unless a shown cell has become blocked or
  unseen; then the group is planned again at release. The ghosts vanish at release; nothing stays or fades.
- Escape or the other mouse button while held drops the order: neither release gives one.

## What is drawn

A ghost of every unit at the cell it will head for (`FootClass::Move_Order` applied to its target), all in one flat
green (`GHOST_RGB` in moveprev.cpp, fill `GpuGhostLook::FILL` = 0.42 with a firmer edge). Several infantry sent to one
cell are drawn on up to five spots of it. The ghosts are drawn as the GPU world view's "show hidden objects" overlay
kind 2 (`fs_gpusprite.sc`): over the world, under every interface record, never in the world pass itself, never by
the CPU. A cell under shroud gets no ghost. Ghosts are not selectable. The classic CPU view shows no ghosts (the
gesture and the orders still work).

## Where units go (`groupmove.h`)

- `[General] GroupMoveFormation=no` (code default): the stock spread of `DisplayClass::Active_Click`, transcribed
  without its side effects (it marked cells with the vein flag `IsToGrowVeins` and called the shared path finder
  `Search.Test_Cell_Walk` and dropped the result). The unit test `tests/groupmove` checks it gives the old cells on
  4000 random maps and groups.
- `GroupMoveFormation=yes` (set by the Definitive overlay `YRPARITY.INI`): each unit keeps its offset from the
  anchor (the unit nearest the group's centre), laid at the clicked cell. A group spread wider than
  `Formation_Reach(n)` = ceil(sqrt(n)) + 2 cells from the anchor is scaled in to that reach, keeping its shape. A
  spot that is not free (seen, same zone as the clicked cell, within 2 height levels, enterable, not taken) moves to
  the nearest free cell within 3 rings; failing that the stock search runs for that unit.
- Both run only on the clicking machine; the cells go out as ordinary order events, one per unit, so the floating
  point of the stock spread never reaches another machine. No save change, no new event.

## Options and keys

- `[Options] MovePreview` (SUN.INI, default yes): options screen, Mouse group, row "Move preview".
- `[General] GroupMoveFormation` (rules, default no; YRPARITY.INI sets yes).
- Bench (`SPAWN.INI [Benchmark]`, viewdiag.cpp): `PreviewFrame` (frame at which the local house's first
  `PreviewCount` (12) movable non-harvester units are selected), `PreviewX`, `PreviewY` (the cell, or the nearest within 12 rings that the selection can be ordered to),
  `PreviewHold` (frames the preview is held, 60; 0 selects only, the control run), `PreviewRelease` (give the
  order through `Active_Click` after the hold). The debug log gets `[MOVEPREVIEW]` lines with each unit's cells.
