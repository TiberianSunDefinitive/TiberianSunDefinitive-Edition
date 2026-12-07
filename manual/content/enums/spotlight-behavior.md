---
enum_id: LightBehaviorType
slug: spotlight-behavior
title: Spotlight behavior
summary: Modes a structure's spotlight beam runs in, from sweeping an arc to holding still or standing undrawn.
representation: integer
bindings:
  key_value_types: []
  scripting_parameter_types: [spotlight-behavior]
source_files: [code/blight.hh, code/blight.cpp, code/building.cpp, code/spotlight.h]
values:
  - { constant: LIGHT_BEHAVIOR_NONE, value: 0, input: "0", meaning: "Beam held in place and not drawn at all." }
  - { constant: LIGHT_BEHAVIOR_SWEEP, value: 1, input: "1", meaning: "Sweep the beam back and forth across an arc centered on the structure's facing." }
  - { constant: LIGHT_BEHAVIOR_CIRCLE, value: 2, input: "2", meaning: "Carry the beam around the structure at a constant rate (the default 360-degree hunting mode on a player's Light Tower under Definitive rules)." }
  - { constant: LIGHT_BEHAVIOR_FOLLOW, value: 3, input: "3", meaning: "Track the nearest enemy soldier or vehicle standing where the beam sat when the mode was set." }
  - { constant: LIGHT_BEHAVIOR_HOLD, value: 4, input: "4", meaning: "Hold the beam where it points: drawn, not moving and not going after enemies. The stop/hold mode a player sets on a Light Tower under the Definitive rules." }
  - { constant: LIGHT_BEHAVIOR_SWEEP_NORTH, value: 5, input: "5", meaning: "Sweep the beam back and forth across the arc facing screen north (up)." }
  - { constant: LIGHT_BEHAVIOR_SWEEP_EAST, value: 6, input: "6", meaning: "Sweep the beam back and forth across the arc facing screen east (right)." }
  - { constant: LIGHT_BEHAVIOR_SWEEP_SOUTH, value: 7, input: "7", meaning: "Sweep the beam back and forth across the arc facing screen south (down)." }
  - { constant: LIGHT_BEHAVIOR_SWEEP_WEST, value: 8, input: "8", meaning: "Sweep the beam back and forth across the arc facing screen west (left)." }
---

`Follow` returns to the tower's idle behavior (the standing mode saved in `IdleBehavior` under Definitive rules, or `Sweep` otherwise) the moment its quarry dies, cloaks, or moves beyond [`SpotlightMovementRadius`](/keys/spotlightmovementradius/), which makes it a temporary state rather than a standing one. A beam placed by a classic scenario starts in `Sweep` (`1`), while a player's newly placed Light Tower under Definitive rules starts in `Circle` (`2`), rotating 360 degrees and automatically searching for nearby enemy ground units and infantry. Clicking the selected Light Tower or pressing Deploy steps through six player modes: `Circle` (`2`) -> `Sweep North` (`5`) -> `Sweep East` (`6`) -> `Sweep South` (`7`) -> `Sweep West` (`8`) -> `Hold` (`4`, hover label `stop`) -> `Circle` (`2`); scenario towers in legacy `Sweep` (`1`) also step into `Sweep North`. `0` is only reached by a map or trigger asking for it. Which modes run the intruder scan, and when, is covered by [`SpotlightRadius`](/keys/spotlightradius/).

:::caution[A value outside the nine is drawn but never moves]
The nine modes (`0` to `8`) are the whole of this domain and no branch of the beam logic answers to anything else. All five sweep modes (`1` and `5` to `8`) run the intruder scan; under the Definitive rules `2` (`Circle`) and `4` (`Hold`, shown as `stop` on the hover label) also run the intruder scan while only `2` searches for enemies to track. A beam holding a figure above `8`, or a negative one, is still visible, since only `0` suppresses the drawing, but nothing moves it and nothing scans from it, so it sits over one spot until [something sets its behavior again](/mapping/actions/taction-change-spotlight-behavior/).
:::
