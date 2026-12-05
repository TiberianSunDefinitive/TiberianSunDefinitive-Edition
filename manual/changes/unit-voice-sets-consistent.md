---
title: Unit voices reach the Abandoned War Factory units and follow every pick of the sound tool
category: fix
release: 26.12.3
targets:
- type: system
  id: audio-options
  effect: changed
---

The tanks, Humvee, APC, MLRS, artillery and flame tank of the Abandoned War
Factory, and the map-placed flame tank, spoke only with the original vehicle
voice. They now draw Tiberium Wars crew voices like their Tiberian Sun
counterparts, chosen by the side that owns them: built by GDI, the Mammoth tank
speaks with the Mammoth crew, the APC with the APC crew, the Humvee with the
Pitbull crew and the other vehicles with the battle-tank and light-vehicle crews;
built by Nod, the tanks and APC speak with the Scorpion tank crew, the Humvee
with the buggy driver, the artillery and MLRS with the artillery crew and the
flame tanks with the flame-tank crew. The original voice keeps its usual share.

Three picks made in the sound assignment tool had not reached the game. A unit
whose added voices were all removed in the tool (the civilian technician) kept
speaking with the voices of the next profile that names it; an empty voice list
now keeps it on its original voice. The carryall now speaks with the Tiberium
Wars carryall pilot on both sides, and the second harvester type with the
harvester crews, as picked. Two civilian voices that never spoke because they
lacked a select or a move answer now have one, so farm owners and workers are
heard among the civilians.
