---
key: EnvFlora
scope: tile-controls
summary: Terrain types of a theater that sound like Tiberium flora.
when_omitted:
  kind: value
  value: ""
  note: Only the types the same key in `SPATIAL.INI` names sound like it.
---

Lists the beginnings of TerrainType names, separated by commas. In the [ambient sounds](/systems/audio-options/#ambient-layer) a terrain object whose type begins with one of them is heard as Tiberium flora while this theater is loaded. The names add to those of `EnvFlora` in `SPATIAL.INI`, which holds for every theater.
