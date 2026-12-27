---
key: WildSense
summary: "The distance in cells at which a creature notices its prey."
see_also: [WildBehavior, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "0"
---

The figure is held between 0 and 15. For `WildBehavior=Shock` it is also how far the shock runs through water, for `Sting` the distance within which it stings, and for `Rod` how far a discharge reaches. An `Ambush` type that is up keeps after prey two cells beyond the figure.
