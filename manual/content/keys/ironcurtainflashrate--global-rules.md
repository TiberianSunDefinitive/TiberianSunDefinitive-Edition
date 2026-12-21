---
key: IronCurtainFlashRate
scope: global-rules
summary: "Frame interval between steps through `IronCurtainPulseTable` while Iron Curtain protection is active."
when_omitted:
  kind: value
  value: "8"
---

Determines how many frames elapse before advancing to the next pulse brightness phase. Non-positive values fall back safely to `1` frame per phase.
