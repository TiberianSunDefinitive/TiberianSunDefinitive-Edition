---
key: IronCurtainPulseTable
scope: global-rules
summary: "List of raw brightness offsets cycled while an object is protected by the Iron Curtain."
when_omitted:
  kind: value
  value: "-16,-15,-14,-13,-12,-13,-14,-15"
---

Each entry is multiplied by `IronCurtainFlashIntensityMultiplier` and added to the rendered brightness, clamped to `[0, 2000]`. An empty list leaves object brightness unchanged.
