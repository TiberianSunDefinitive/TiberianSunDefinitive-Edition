---
key: CollapseChance
summary: Percent chance that a destroyable cliff comes down when something reaches its cell.
see_also: ["IsRailgun", "IsSonic"]
when_omitted:
  kind: value
  value: "100"
---

The roll is made only for a cell the theater marks as a destroyable cliff. Four things make it: an explosion, wherever it goes off; the point at which an [`IsRailgun=yes`](/keys/israilgun/) beam is stopped by rising ground; the cell that beam finally settles on; and every cell an [`IsSonic=yes`](/keys/issonic/) wave has swept across, once on every frame the wave lives — the wave damages its whole accumulated swathe again each frame, so a cliff under a sonic beam is rolled for many times over.

The figure is a percentage: `100` brings the cliff down on every hit, `0` on none, and anything above `100` behaves as `100`. Under a sonic beam the figure barely matters: any value above zero brings the face down almost at once, since every cliff cell the wave has reached is rolled for again on every frame the wave lives.

In the GPU world view with `[Video] DamageDetail=yes`, a collapse is also drawn as an event. The map still changes in one frame, as before, but the old face stays on screen for about two seconds as slabs that tremble, crack, break loose and slide down the slope, with dust, thrown rock, a ground ring, a flash of light, a small shake of the picture and scree and rubble left on the ground. The shake follows the Screen shake accessibility option. Nothing drawn changes the cliff, passability, saves or the simulation.
