---
format_id: action-ini
title: ACTION.INI
summary: Maps action names to normal and shroud mouse cursors defined in MOUSE.INI.
kind: file
filenames:
  - ACTION.INI
source_files:
  - code/mouse.cpp
  - code/display.cpp
  - code/init.cpp
---

The optional `[ActionTypes]` section overrides the normal and shroud cursors of stock actions or registers display-only custom actions for consumers such as [`CursorAttack`](/keys/cursorattack/) and [`CursorStayAttack`](/keys/cursorstayattack/).

```ini title="ACTION.INI"
[ActionTypes]
Move=CanMove,CanMove
CustomArtIn=ArtilleryLock,CanMove
PlaceBeacon=PlaceWaypoint,PlaceWaypoint
```

Each entry holds two comma-separated cursor names defined in [`MOUSE.INI`](/formats/mouse-ini/): `<Mouse>,<ShadowMouse>`.

- `<Mouse>` applies over visible ground or objects; `<ShadowMouse>` applies over empty shroud.
- Entries that reference unknown cursor names or contain malformed field counts are ignored without altering existing mappings.
- Stock action names match the built-in `ActionType` names, with aliases `RallyToPoint` (`Rally To Point`) and `AttackSupport` (`Attack Support`). Display-only beacon actions (`PlaceBeacon`, `PlaceBeacon1`–`PlaceBeacon7`, `SelectBeacon`) are also pre-registered.
- Unknown action names add display-only entries that never alter click orders or `Mouse_Left_Release` dispatch.
- The `NoMove` move-to-shroud rule (`MoveToShroud=yes`) continues to select the `Move` action's shroud cursor, and weapon-specific attack cursors apply only when not hovering over empty shroud.

The file is loaded at startup and reloaded after [`MOUSE.INI`](/formats/mouse-ini/) whenever a side's archives are mounted in `Prep_For_Side`.
