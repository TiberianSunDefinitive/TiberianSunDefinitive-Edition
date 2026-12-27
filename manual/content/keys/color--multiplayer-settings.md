---
key: Color
scope: multiplayer-settings
label: Preferred multiplayer color
see_also: ["Handle", "Side"]
when_omitted:
  kind: value
  value: "0"
---

The number is a position in the multiplayer color list, counted from zero: gold, red, blue, green, orange, sky blue, purple, pink, teal, aqua, lime, crimson, brown, olive, salmon, charcoal. It preselects the color in the skirmish setup and in the [classic network lobby](/systems/cncnet-lobby/#classic-network-lobby), and choosing another color there writes the new position back. So does the host of that lobby: whenever the options it sends carry a different color beside the player's handle, the player is moved to that color and it becomes the remembered choice.

A position outside the list counts as `0`.
