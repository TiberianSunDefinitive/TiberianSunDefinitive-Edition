---
key: AutoSaveMinutes
summary: "The minutes of real time between automatic saves."
see_also: ["AutoSaveInterval"]
when_omitted:
  kind: value
  value: "5"
---

Read from `[Options]` as 1 to 60. In single-player games the interval is measured in real time; time spent paused, in a menu or with the window out of focus does not count. A multiplayer auto-save counts frames. A file that only has the older `AutoSaveInterval` has it converted to minutes.
