---
key: WildRodStrikes
summary: "Lightning strikes a creature takes in before it discharges."
see_also: [WildRodRange, WildSense, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "0"
---

After this many strikes a `WildBehavior=Rod` creature hits the nearest unit within [`WildSense`](/keys/wildsense/) cells with its primary weapon. It holds the charge until a unit is near, and loses it when the storm ends. With `0` it never discharges.
