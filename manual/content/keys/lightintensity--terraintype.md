---
key: LightIntensity
scope: terraintype
label: "Terrain LightIntensity"
summary: "The brightness of the glow cast by a terrain object."
when_omitted:
  kind: value
  value: "0"
---

On a terrain type, sets the light intensity at the object's cell; requires `IsLightEnabled=yes`, positive intensity, and positive `LightVisibility`.
