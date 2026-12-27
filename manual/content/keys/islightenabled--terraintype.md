---
key: IsLightEnabled
scope: terraintype
summary: "Enables a terrain object to create a LightSourceClass on placement."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes` with positive `LightIntensity` and `LightVisibility`, placing the terrain object creates and enables a light source removed on limbo or destruction.

In the Pacific Northwest theater the light shines only at night, coming on at dusk and going out at dawn. That of an object with a [`LivingRound`](/keys/livinground/) does so in every theater. Modern HD's GPU world view draws it as a lamp instead of raising the light of the cells: a pool on the ground, in the color of the object's tints, that falls on units and is stopped by walls. This is drawing alone and does not depend on the settings of other players.
