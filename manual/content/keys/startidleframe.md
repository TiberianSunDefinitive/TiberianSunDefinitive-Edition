---
key: StartIdleFrame
summary: "First frame of the stationary idle sequence for a shape vehicle."
see_also: ["IdleRate", "IdleFrames", "StartWalkFrame"]
when_omitted:
  kind: computed
  note: "Uses StartWalkFrame."
---

Set in a unit image section of `ART.INI`. Used when `IdleRate` is positive and the vehicle is stationary with no firing or death frame active. Negative values fall back to `StartWalkFrame`.
