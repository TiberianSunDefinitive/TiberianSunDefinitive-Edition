---
key: AutoSaveCount
scope: client-settings
label: "Auto-save ring size"
see_also: ["AutoSaveMinutes", "AutoSaveInSkirmish"]
when_omitted:
  kind: value
  value: "5"
---

```ini title="sun.ini"
[Options]
AutoSaveCount=5
```

Maximum number of rotating auto-save files kept per single-player ring (campaign, skirmish and World Domination Tour separately), clamped from `0` to `9` on load and save. Setting `0` disables the rotating single-player auto-save ring while leaving frame-based multiplayer saves active. The default is `5` (`AutosaveClass::SLOT_COUNT`), capped at `9` (`MAX_SLOT_COUNT`) so slot numbers stay a single digit.
