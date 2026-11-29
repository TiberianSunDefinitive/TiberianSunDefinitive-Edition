---
title: Soldiers that Tiberium hurts keep out of it
category: feature
release: 26.11.13
targets:
- type: key
  id: AvoidTiberium
  effect: added
- type: key
  id: TiberiumPathCost
  effect: added
---

Under the Definitive rules, an infantry unit that Tiberium hurts pays `TiberiumPathCost` times the usual for each Tiberium cell its route crosses, so it goes around small patches and through a field only when the detour is long or there is no other way. A route is never closed. An idle soldier on a Tiberium cell (a finished move, or standing on guard) steps once to the nearest free clear cell within three cells; a soldier on Hold Ground, in combat, in a team, loading or garrisoning, or on a capture or sabotage order stays. `AvoidTiberium=no` in `[General]` restores the old behavior. This changes the simulation under the Definitive rules.
