---
key: EnvChemRadLevel
summary: "Trim for the zoomed-in toxic chemical radiation layer over swamp and mold."
when_omitted:
  kind: value
  value: "0.75"
---

Read from `[Ambience]` in `SPATIAL.INI` as `0.0` to `4.0`. Scales `Env_ChemRad` over swamp goop, crystal ground, and blue mold as the camera zooms past `1.1x` toward `2.0x`.
