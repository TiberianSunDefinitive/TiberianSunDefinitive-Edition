---
title: Unit stances for aggressive, guard, hold ground and hold fire
category: feature
release: 26.11.11
targets:
- type: command
  id: AggressiveStance
  effect: added
- type: command
  id: HoldFire
  effect: added
- type: command
  id: HoldGround
  effect: changed
- type: command
  id: GuardObject
  effect: changed
- type: command
  id: StopObject
  effect: changed
---

Under the Definitive rules a player's armed ground units have a stance that persists through orders until Stop. Aggressive (Alt+G) attacks any enemy unit or structure in sight and returns to its post; Guard is the default and is the Guard order (G); Hold ground (Alt+H) now fires inside weapon range, never chases, and keeps the stance through move orders; Hold fire (Alt+F) never fires on its own. The command bar gains Aggressive and Hold fire buttons after Hold ground, and each stance shows a small letter to the owner. The stance is kept in saves (save format 0x000239) and in the checksum. The old hold ground answered a shot from within sight range by chasing the shooter; it no longer does.
