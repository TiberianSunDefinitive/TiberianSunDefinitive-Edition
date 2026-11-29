---
key: InfantryAnimLog
summary: "Whether the debug log records infantry stuck in an animation."
see_also: ["Developer"]
when_omitted:
  kind: value
  value: "no"
---

Read from `[Developer]`, and takes effect while Developer mode is on. A line is logged when an infantry soldier stays in the same non-idle animation for `InfantryAnimLogFrames=` game frames (300 by default).
