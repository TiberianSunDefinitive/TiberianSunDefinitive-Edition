---
key: WildHeight
summary: "The height in leptons at which a floating creature hovers."
see_also: [HoverHeight, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "0"
---

Used by a type with [`Habitat`](/keys/habitat/) and the levitation locomotor. `0` means [`HoverHeight`](/keys/hoverheight/), which the stock Tiberium Floater uses. A terrain level is about 104 leptons. A `WildBehavior=Drift` type follows the ground at this height, rising or falling at most 10 leptons a frame.
