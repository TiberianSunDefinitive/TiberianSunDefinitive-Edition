---
key: WindDirection
summary: The facing that smoke and gas particles drift toward.
see_also: [WindEffect, BehavesLike]
when_omitted:
  kind: value
  value: "-1"
---

The value sets the prevailing wind. A value of 0 points north. Each step turns 45 degrees clockwise, ending at 7 for northwest. A missing value or a value outside that range starts the wind toward the east.

When weather is active, the wind turns smoothly and reaches a new heading every 90 game seconds. Each heading stays within 90 degrees of the prevailing direction. Exhaust and weather effects can follow the smooth turn. Gas, weak gas and smoke use the nearest of the eight facings. See [WindEffect](/keys/windeffect/) for how each particle responds.
