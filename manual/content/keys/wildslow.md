---
key: WildSlow
summary: "Percent of its speed that a stung unit loses."
see_also: [WildSlowTime, WildBehavior, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "0"
---

Applies to every unit a `WildBehavior=Sting` type hits, for [`WildSlowTime`](/keys/wildslowtime/) seconds. A second sting starts the time again and does not add to the loss. The unit keeps moving even at `100`.
