---
title: Garrisoning a civilian structure no longer trips campaign triggers
category: fix
release: 0.2.38
targets:
- type: event
  id: TEVENT_DESTROYED_ANY
  effect: changed
---

In a campaign mission, soldiers who garrison a civilian structure, or who leave it
so that it reverts to its neutral owner, no longer count as capturing or destroying
it. The structure's tag sees no "destroyed" or "entered" event, so a mission that
loses when a civilian building is destroyed, such as GDI 2, is no longer lost by
garrisoning one. Tags stay attached and still fire when the structure really is
destroyed. Skirmish and multiplayer games are unchanged.
