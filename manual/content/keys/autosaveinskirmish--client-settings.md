---
key: AutoSaveInSkirmish
scope: client-settings
label: "Skirmish auto-save"
see_also: ["AutoSaveCount", "AutoSaveMinutes"]
when_omitted:
  kind: value
  value: "yes"
---

```ini title="sun.ini"
[Options]
AutoSaveInSkirmish=yes
```

Whether automatic timed saves run during skirmish matches (`GAME_SKIRMISH`). Campaign automatic saves and multiplayer frame-based automatic saves are unaffected; with `AutoSaveInSkirmish=no`, skirmish matches skip automatic real-time ticks and due checks in `SaveManagerClass` while keeping manual quick saves available. Defaults to `yes`.
