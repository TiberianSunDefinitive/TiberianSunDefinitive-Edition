---
key: IdleFrames
summary: "Number of frames per facing in the stationary idle sequence for a shape vehicle."
see_also: ["IdleRate", "StartIdleFrame", "WalkFrames"]
when_omitted:
  kind: computed
  note: "Uses WalkFrames."
---

Set in a unit image section of `ART.INI`. Used when `IdleRate` is positive and the vehicle is stationary with no firing or death frame active. Values of `0` or less fall back to `WalkFrames`.
