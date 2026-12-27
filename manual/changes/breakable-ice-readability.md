---
title: Clearer visuals, fracture effects, hover warnings, and fixed break audio for breakable ice
category: feature
release: 26.12.20
targets:
- type: system
  id: gpu-world-view
  effect: changed
- type: key
  id: IceCrackingWeight
  effect: changed
- type: key
  id: IceBreakingWeight
  effect: changed
- type: key
  id: IceCrackSounds
  effect: changed
---

Snow-theater breakable ice now gives immediate visual, audio, and hover feedback without changing simulation rules, weights, or refreeze timing:

- **Cracked-ice terrain contrast and immediate GPU refresh**: Fixes a terrain shader bug where 4x HD ice had zero relief and crack-edge glint (because ice has zero plain-ground share) and brings ice shading to the terrain-sheet path too. Cracked ice now carves darker frigid-water fissures with brighter fractured crystal rims and stronger subsurface seepage, and cracking, breaking, growing, or refreezing refreshes the GPU ice and water fields on the next frame instead of waiting for the rolling row sweep.
- **Fracture, shatter, and refreeze effects (`IceFX`)**: Cracking ice emits a radiating dark fracture web, expanding frost stress ring, brief specular glint, flying ice chips, and a subtle tremor. Breaking ice emits water splash plumes, ballistic ice shards, drifting floating floes, rising mist, and `WaterDisp` surface ripples even when broken by weapon fire with no vehicle present; refreezing emits a soft crystallization ring. Sinking vehicles on broken ice also now drive water displacement waves.
- **Hover, MovePreview, radar, and tactical warnings**: Hovering unshrouded snow ice shows a concise terrain tooltip (`Thin Ice`, `Cracked Ice`, and risk states for heavy vehicles or `Ctrl` force-fire with wall/fire weapons). With heavy vehicles selected, force-firing an ice-breaking weapon, or previewing a group move (`MovePreview`), risky ice cells and nearby cracked tiles receive ground diamond outlines and a cursor-adjacent tag. Ice changes now refresh the radar minimap, and local players receive rate-limited warning messages (plus the restored Westwood ice warning line in non-campaign matches with extended announcer lines enabled) when their vehicles crack or break ice.
- **Audio fix**: `MapClass::Break_Ice` no longer plays an ice-crack sound before validating the 2x2 water/ice block or duplicates the crack sound on the same frame, and now plays a water splash when empty ice shatters open.
