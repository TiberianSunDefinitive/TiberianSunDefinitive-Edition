---
key: IsLightEnabled
scope: terraintype
summary: "Enables a terrain object to create a LightSourceClass on placement."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes` with positive `LightIntensity` and `LightVisibility`, placing the terrain object creates and enables a light source removed on limbo or destruction.
