---
title: Civilians stay neutral in skirmish and multiplayer, and their parked cars can be taken
category: fix
release: 26.12.15
targets:
- type: system
  id: ai-team-execution
  effect: changed
- type: key
  id: Commandeer
  effect: changed
---

In skirmish and multiplayer matches, passive civilian houses (`MultiplayPassive=yes`) are no longer treated as enemies:

- Computer attack waves, economic raids, idle aircraft patrols, super weapons, and house anger outside campaign now exclude passive houses, so computer forces no longer sweep through town structures, civilian traffic, or map Easter eggs.
- Hovering or clicking on unheld civilian people, vehicles, or structures (including fogged structures) no longer offers an unforced attack order, and moving units and infantry route around unarmed civilian structures, vehicles, and pedestrians instead of shooting through them as destroyable blockages. Force-fire still attacks civilians and their structures, and hostile Tiberium lifeforms stay attackable without force-fire.
- Parked civilian cars, pickups, buses, recreational vehicles, and trucks listed by a skirmish or multiplayer map's traffic team types (such as on Cityscape) can now be commandeered, and mixed selections promote enter or capture orders when the lead unit has no offensive action on the target. Vehicles actively driving in a scripted team remain unavailable, and campaign missions are unchanged.
