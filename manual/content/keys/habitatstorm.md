---
key: HabitatStorm
summary: "Lets a creature exist only while an ion storm lasts."
see_also: [Habitat, WildBehavior, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "no"
---

With `yes`, a type with [`Habitat`](/keys/habitat/) can be placed only during an ion storm. When the storm ends, a type with `WildBehavior=Drift` dries up and sinks. Any other type loses a tenth of its strength every second, starting two seconds after the end.
