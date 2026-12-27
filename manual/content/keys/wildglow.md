---
key: WildGlow
summary: "The color of an animal's own light, as red, green and blue."
see_also: [WildGlowPower, WildGlowReach, WildGlowStorm, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "none"
---

Art key of a type with [`Habitat`](/keys/habitat/). At night the self-lit pixels of its true-color picture take on this color, and a faint light of the same color falls on the ground below it. Without the key the animal gives no light; the self-lit pixels of its picture still keep their own brightness in the dark. Three numbers from 0 to 255.

A hidden animal gives no light. An open `WildBehavior=Rod` type shines at about a third of its strength, brighter with every lightning strike it has drawn, and flashes when it discharges. A `WildBehavior=Drift` type flickers irregularly. With the "Reduce flashes" option on there is no flash and no flicker. The light is only drawn and never affects the match.
