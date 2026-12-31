---
title: Draw the loose rocks of the maps from 3D models
category: feature
release: 26.12.21
targets:
- type: key
  id: Vehicle3D
  scope: client-settings
  effect: changed
---

The loose rocks of maps (`SROCK01` to `SROCK05` and `TROCK01` to `TROCK05`) are drawn from a model when `HD\Vehicles\` holds one for the theater whose picture the rock uses: `SROCK01.TSM` for the `TEM` pictures, `SROCK01_W.TSM` for the `SNO` pictures and `SROCK01_` with the extension for any other, such as `SROCK01_PNW.TSM`. Without a model they keep their pictures.
