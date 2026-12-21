---
key: PipDrawOrder
summary: "Order in which this Tiberium type's storage pips are drawn."
see_also: ["PipIndex", "WeedPipIndex"]
when_omitted:
  kind: computed
  note: "1 for the first Tiberium type, 0 for all others (drawn first)."
---

Set in a Tiberium type section of `RULES.INI`. Lower values draw earlier in harvester, refinery and silo pip rows; ties break by ascending Tiberium slot index.

Stored amounts, capacity and economy values are unaffected.
