---
key: EscortRange
summary: Distance, in cells, at which an area-guarding unit guarding another unit returns to its charge when idle.
see_also: [AbandonTargetEscortRange]
---

Positive values are stored internally as leptons (`cells * 256`). Non-positive values leave the range unset and fall back to the stock threat-range follow distance. Area guard on a cell ignores this key.
