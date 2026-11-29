---
title: Add techno combat and targeting flags
category: feature
release: 0.2.40
targets:
- type: key
  id: AILegalTarget
  effect: added
- type: key
  id: CanPassiveAcquire
  effect: added
- type: key
  id: CanRetaliate
  effect: added
- type: key
  id: DecloakToFire
  effect: added
- type: key
  id: ImmuneToEMP
  effect: added
- type: key
  id: DontScore
  effect: added
- type: key
  id: Soylent
  effect: added
---

Any unit, infantry, aircraft or building type can now set `AILegalTarget=no` (the computer never picks it as a target), `CanPassiveAcquire=no` (it does not pick targets on its own), `CanRetaliate=no` (it does not answer fire), `DecloakToFire=no` (it fires while cloaked), `ImmuneToEMP=yes`, `DontScore=yes` (its death earns no experience or score) and `Soylent=` (the refund when sold, replacing the normal one). Defaults keep current behavior.
