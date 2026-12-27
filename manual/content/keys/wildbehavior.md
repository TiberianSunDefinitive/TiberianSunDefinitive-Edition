---
key: WildBehavior
summary: "What a creature with a habitat does."
see_also: [Habitat, WildSense, WildQuiet, "system:tiberium-wildlife"]
when_omitted:
  kind: value
  value: "None"
---

Read only for a type with [`Habitat`](/keys/habitat/). One of:

| Value | Behavior |
| --- | --- |
| `None` | Guards like any other unit |
| `Shock` | Drifts at its prey; its weapon hits everything in the connected water around it |
| `Sting` | Ignores everybody except what passes right under it |
| `Ambush` | Lies hidden until prey is near, attacks, and hides again |
| `Drift` | Comes with an ion storm and is carried by its wind; for vehicles with the levitation locomotor |
| `Rod` | Never moves; draws the lightning of an ion storm and discharges it |
| `Pack` | Hunts by ear around the place it entered the map |

A name that is not in the table reads as `None`. A type with a behavior chooses its prey by that behavior alone: every ground unit of a player's side that is not allied with its owner. It never chooses aircraft, structures, units on a bridge or other creatures with a habitat. `Shock` ignores units on land, and `Ambush` and `Pack` ignore prey that they can neither hit from where they are nor get to without leaving their habitat.
