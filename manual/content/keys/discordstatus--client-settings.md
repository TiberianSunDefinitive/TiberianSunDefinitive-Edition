---
key: DiscordStatus
scope: client-settings
label: Discord status (CnCNet copy)
when_omitted:
  kind: value
  value: "1"
---

Read from `[CnCNet]` in `sun.ini`, the copy of `[Discord] Status` that the CnCNet client and earlier builds use; 0 turns the Discord status off whatever `[Discord] Status` says. The game writes the same value to both sections. The test harness sets it to 0 in a test copy's `sun.ini`.
