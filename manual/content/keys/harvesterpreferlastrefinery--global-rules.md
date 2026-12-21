---
key: HarvesterPreferLastRefinery
scope: global-rules
label: Prefer Tiberium near last refinery
summary: Weights ordinary ring-search Tiberium picks by richness and distance to the harvester's last refinery.
when_omitted:
  kind: value
  value: "no"
---

Read from `[General]` in `RULES.INI`. When set to `yes`, ordinary harvester ring searches (`HarvesterAutoSeek=no`) score each candidate cell as `TiberiumValue * 100 - DistanceToLastRefinery` whenever the harvester records an active, non-limbo refinery (either the refinery that created it as a free unit or the last refinery where it unloaded). When set to `no`, ordinary ring searches rank cells solely by `TiberiumValue`.

```ini title="rules.ini"
[General]
HarvesterPreferLastRefinery=yes
```
