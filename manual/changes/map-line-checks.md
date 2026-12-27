---
title: Skip map lines the game cannot use
category: fix
release: 26.12.20
targets:
- type: format
  id: scenario-objects
  effect: changed
- type: format
  id: scenario-terrain
  effect: changed
- type: key
  id: NodeCount
  effect: changed
- type: key
  id: Player
  scope: scenarios
  effect: changed
- type: key
  id: Theater
  scope: scenarios
  effect: changed
- type: key
  id: LocalSize
  effect: changed
- type: key
  id: StartingDropships
  effect: changed
- type: key
  id: AllowableUnits
  effect: changed
- type: key
  id: AllowableUnitMaximums
  effect: changed
- type: key
  id: Brief
  effect: changed
- type: system
  id: campaign-progression
  effect: changed
- type: key
  id: BridgeMiddle1
  effect: changed
---

A row with fewer fields than its section needs is skipped, and the debug log names it. That goes for objects, the base plan, triggers, smudges and tunnels. An object whose cell lies outside the playfield is left out, and so is a tunnel that leads there. A unit can be ordered through a tunnel whose exit cell holds no tunnel of its own. A chain of linked triggers or a line of vehicles that leads back to its own start loses the link that closes it.

A mission whose `Player=` names a house the map does not have cannot be read. An unknown `Theater=`, a playable area without a cell, and a damaged `[IsoMapPack]` or `[IsoMapPack2]` section stop the load with the message that the map data is damaged. When the next mission of a campaign cannot be read, the game returns to the main menu.

`StartingDropships=` counts from `0` to `3`. Its loadout screen opens in missions and skirmishes only, and `AllowableUnits=` puts no structures on it. A type there without a number in `AllowableUnitMaximums=` has no limit. A movie name in `Brief=` may have all 31 characters the `[Movies]` list keeps. A high bridge section that lacks the middle cell of its piece takes no damage. The maps that ship with the game load as before.
