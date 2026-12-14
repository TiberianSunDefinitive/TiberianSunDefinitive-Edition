---
key: VeinsGrowOnSlopes
scope: global-rules
label: "Veins grow on slopes"
when_omitted:
  kind: value
  value: "no"
---

Read from `[General]`. At `yes`, veins on standard, corner and steep ramps (`1` through `16`) follow the rules of flat ground: a standard ramp that turns mature draws its neighbors into the field at once instead of waiting for the frontier, a ramp cell that is harvested keeps a thin vein piece beside mature neighbors and is queued to grow back instead of going bare, and mature vein on a ramp [attacks](/systems/veins/#standing-in-veins) whatever stands in it. At `no`, a harvested slope stays bare until a neighbor regrows, which leaves bare bands and loose patches through a field that weed eaters work. Double ramps still never take veins. The game's rules set it to `yes`.

```ini title="rules.ini"
[General]
VeinsGrowOnSlopes=yes
```
