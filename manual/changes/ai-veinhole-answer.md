---
title: Computer players attack a veinhole that harms them
category: fix
release: 26.12.17
targets:
- type: system
  id: veins
  effect: changed
---

A skirmish computer player on the new AI now answers a veinhole whose veins threaten it. When the veins have destroyed two of its units or structures, taken 600 hit points off them, reached within 12 cells of its base centre, or lie beside its harvesters on three looks, it sends a force of idle direct-fire vehicles to destroy the veinhole: at least three and at most six, those doing the most damage against the veinhole first, never deploy-to-fire artillery and never a unit of a defence that is fighting, none in the opening minutes and none while its base is under attack. With fewer than three idle, the attack teams still gathering at home give the vehicles missing to three; each keeps at least one unit and leaves with its wave as planned, and a team that has left, a raid and a team still being filled give none. If that is not enough either, the computer waits until it has three instead of sending fewer. Foot soldiers stay home, since the veinhole's gas kills them. A vehicle too damaged to fight stays home too, and one that was sent joins no team and no escort until the veinhole is gone or it takes another target. If the veinhole still stands 4,500 frames after the force went, the computer tries again three game minutes later while the veins stay at its base or have killed any of its units since. Before, only a unit the veins happened to hurt while it stood idle went for the veinhole, on its own. Vein growth is unchanged. Computer players on the classic AI, in Horde Defence and in campaign missions play as before.
