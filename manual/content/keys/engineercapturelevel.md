---
key: EngineerCaptureLevel
summary: The fraction of maximum strength at or below which an engineer captures rather than damages a non-allied structure under Multi-Engineer.
see_also: ["system:capture", "EngineerDamage"]
when_omitted:
  kind: value
  value: "0.25"
---

Sets the health-fraction cutoff (default `0.25` via `EngineerMulti::DEFAULT_CAPTURE_LEVEL`) used by both cursor checks and engineer arrival when the multiplayer Multi-Engineer option is active outside campaign games (`Session.Type != GAME_NORMAL && Session.Options.CrapEngineers`). Above this fraction on a non-indestructible structure, the cursor yields `ACTION_DAMAGE` and arrival deals [`EngineerDamage`](/keys/engineerdamage/) instead of capturing. At or below this fraction — or on an indestructible structure — the engineer shows the enter cursor and captures immediately.

`FIRESTRM.INI` ships unused legacy defaults `(EngineerCaptureLevel=1.0, EngineerDamage=0.0)`; `EngineerMulti::Normalize_Firestorm_Defaults` restores the active pre-Firestorm pair (`0.25`, `1/3`) when that exact legacy pair overwrites them.
