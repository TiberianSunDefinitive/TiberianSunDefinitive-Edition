---
key: Side
scope: multiplayer-settings
label: Preferred multiplayer side
see_also: ["Handle", "Color"]
when_omitted:
  kind: unchanged
  note: The side already chosen this run, which is the first house in the rules when the game starts.
---

The value is a house identifier, matched without regard to letter case against both the section names and the display names of the loaded houses. What gets stored is that house's position in the list. The skirmish setup and the [classic network lobby](/systems/cncnet-lobby/#classic-network-lobby) use the position to preselect the side, and they offer only the houses marked as multiplayable.

:::caution[An unknown house name is invented rather than rejected]
A name that matches no loaded house creates a house under that name and stores its position, which lies past the end of the multiplayable list. The first multiplayable house is then preselected. The invented house stays in the list for the rest of the run.
:::
