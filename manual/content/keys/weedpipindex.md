---
key: WeedPipIndex
summary: "Pip frame drawn for weed harvesters and waste facilities."
see_also: ["PipIndex", "PipDrawOrder"]
when_omitted:
  kind: value
  value: "1"
---

Set in `[AudioVisual]` of `RULES.INI`. Controls the frame index drawn for filled pips on weed harvesters and `IsWeeder=yes` buildings. Values outside the loaded pip shape frame count fall back to frame `1` (`PIP_GREEN`).

Stored amounts, capacity and economy values are unaffected.
