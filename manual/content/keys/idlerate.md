---
key: IdleRate
summary: "Frame interval at which a stationary shape vehicle advances its idle animation."
see_also: ["StartIdleFrame", "IdleFrames", "WalkRate"]
when_omitted:
  kind: value
  value: "0"
---

Set on a techno type in `RULES.INI` or overridden in its image section of `ART.INI`. Values of `0` or less disable stationary idle frame cycling. When positive, a stationary SHP vehicle advances its local idle counter once every `IdleRate` frames without altering `TotalFramesWalked` or voxel rendering.

Firing and death sequences take priority over idle frames.
