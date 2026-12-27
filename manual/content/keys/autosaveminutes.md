---
key: AutoSaveMinutes
summary: "The minutes of real time between automatic saves."
see_also: ["AutoSaveInterval"]
when_omitted:
  kind: value
  value: "5"
---

Read from `[Options]` as 1 to 60. In single-player games the interval is measured in real time; time spent paused, in a menu or with the window out of focus does not count. A multiplayer auto-save counts frames and keeps the interval its launch file names. A file that only has the older `AutoSaveInterval` has it converted to minutes. The options row "Auto-save" (Game) offers Off, 2, 5, 10 and 15 minutes; Off leaves this value as it was, and a value set by hand stays until the row is changed.
