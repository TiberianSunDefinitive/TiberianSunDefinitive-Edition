---
title: Make aircraft give up targets they cannot fire on
category: feature
release: 0.2.0
targets:
- type: system
  id: aircraft-operations
  effect: changed
---

With `[General] AircraftGiveUpFrames=` above 0, an aircraft drops a target it
has been unable to fire on for that many consecutive game frames: a target
hidden by stealth, or, during an attack, one that both of its weapons refuse,
such as a landed target for an anti-air-only weapon. An attacking aircraft of a
human player then returns to base; a computer player's takes another target it
can hit, or returns to base. The attack also uses the secondary weapon when
only that weapon can hit the target. The code default is `0`, which keeps the
original rule: a hidden enemy target is dropped at once and a hidden allied
target is kept. The Definitive rules set `45`.
