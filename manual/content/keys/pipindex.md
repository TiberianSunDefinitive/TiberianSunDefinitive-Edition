---
key: PipIndex
summary: "Pip frame drawn in storage rows for this Tiberium type."
see_also: ["PipDrawOrder", "WeedPipIndex"]
when_omitted:
  kind: computed
  note: "1 (green) for the first Tiberium type, 5 (blue) for all others."
---

Set in a Tiberium type section of `RULES.INI`. Controls the frame index drawn for this Tiberium type on harvesters, refineries and silos. Values outside the loaded pip shape frame count fall back to frame `1` (`PIP_GREEN`).

Stored amounts, capacity and economy values are unaffected.
