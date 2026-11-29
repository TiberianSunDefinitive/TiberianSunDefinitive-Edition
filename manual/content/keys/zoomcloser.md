---
key: ZoomCloser
summary: "How strongly the camera zoom brings positional sound closer."
when_omitted:
  kind: value
  value: "0.5"
---

Read from `[Listener]` in `SPATIAL.INI` as 0 to 1. Listener distances are divided by the zoom to this power; 0 keeps the levels unchanged, and the power has no effect while the camera zoom option is off.
