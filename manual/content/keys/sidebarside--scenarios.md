---
key: SidebarSide
scope: scenarios
summary: "Selects the campaign interface side archive and UI colors independently of player country and `SpeechSide`."
when_omitted:
  kind: inherited
  note: "Uses the player's country side (`GDI` or `Nod`) when omitted, empty, `none`, or invalid."
---

Accepts a case-insensitive registered side name or valid non-negative side index in `[Basic]` for campaign missions. Unknown tokens do not create new side entries. The selected interface side persists across saves, loads, and restarts; if staging the requested side archive fails, the loader falls back to the country side.
