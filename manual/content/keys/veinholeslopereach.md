---
key: VeinholeSlopeReach
summary: Maximum cardinal steps a veinhole monster may grow on or beyond slopes outside its pit.
see_also: ["system:veins", "VeinsGrowOnSlopes", "MaxVeinholeGrowth"]
when_omitted:
  kind: value
  value: "-1"
---

```ini title="rules.ini"
[General]
VeinholeSlopeReach=2
```

Read from `[General]`. Any negative value is clamped to `-1` and leaves slope growth unlimited, preserving the original, Classic, and CnCNet behavior. At `0`, veins do not grow onto slopes or height steps outside the monster's three-by-three pit.

Positive values cap growth at that many cardinal steps once a path leaves flat ground at the pit's rim height onto a ramp or a different height level. Flat ground at the rim height reachable without crossing a slope still grows freely up to [`MaxVeinholeGrowth`](/keys/maxveinholegrowth/). If flat veins later wrap around a slope and reach a capped cell at a lower count, growth resumes outward from there.

Preplaced veins beyond the limit stay claimed and are not removed when the scenario loads, but they do not expand further and are not re-queued after harvesting. The Definitive rules set `VeinholeSlopeReach=2`.
