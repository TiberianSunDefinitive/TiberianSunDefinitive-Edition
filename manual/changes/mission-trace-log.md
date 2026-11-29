---
title: Mission trace in the debug log
category: feature
release: 0.2.38
targets:
- type: system
  id: trigger-springing
  effect: added
---

`[Debug] MissionTrace=yes` in `SUN.INI` makes the debug log record every trigger that
springs, each of its actions, and every speech request with what became of it: queued,
dropped as a repeat, muted by a disable-speech action, or started. The default is `no`.
Send the log with a report of a mission whose announcements or triggers do not run.
