---
key: StartingDropships
summary: How many dropships the player fills before a mission or a skirmish begins.
see_also: [AllowableUnits, AllowableUnitMaximums]
when_omitted:
  kind: value
  value: "0"
---

```ini title="map file"
[Basic]
StartingDropships=2
```

Any figure above zero opens the loadout screen after the briefing and before the action movie, with five slots to a dropship. A figure above `3` counts as `3`. The units chosen there fill the player house's three dropship slots in order. A reinforcement whose task force names `DSHP` and nothing else then arrives carrying a dropship's load, so the mission's own triggers decide when each one lands. The slot is checked, read and advanced on the reinforcement's own house, and an empty slot delivers nothing. Only the player's house is ever given a loadout, so a dropship reinforcement sent for any other house never arrives. Zero skips the screen entirely, which is what nearly every mission does. A match against other machines starts without the screen, whatever the figure.

[`AllowableUnits`](/keys/allowableunits/) decides what the screen offers.
