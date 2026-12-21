---
key: IronCurtainFlashIntensityMultiplier
scope: global-rules
summary: "Brightness multiplier applied to each Iron Curtain pulse table entry."
when_omitted:
  kind: value
  value: "50"
---

Multiplies the active entry from `IronCurtainPulseTable` before adding it to an object's rendered brightness, clamped to `[0, 2000]`. This affects only visual presentation.
