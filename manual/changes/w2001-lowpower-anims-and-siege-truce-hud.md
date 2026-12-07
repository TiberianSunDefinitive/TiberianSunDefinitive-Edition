---
title: Low-power freeze of ambient building animations, sprite lamp darkening, and Siege truce HUD timer
category: feature
release: 26.12.7
targets:
  - type: system
    id: power
    effect: changed
  - type: system
    id: building-animations
    effect: changed
  - type: system
    id: v2-hud
    effect: changed
---

Refines low-power building presentation and adds an opening-ceasefire HUD readout for Siege and truce modes:

- **Low-power ambient animation hold and lamp darkening**: under Definitive rules (`Disabled_Structure_Anims_Hold`), low power freezes `Powered=yes` animations in non-production ambient slots (`Upgrade1..3` and `Active1..4` on structures such as `GARADR`, `GAWEAP`, `GAHPAD`, and `GACTWR`), suppresses `PoweredLight=yes` overlays, and darkens baked lamp pixels (`GpuSprite_Set_Dark_Lamps` in `anim.cpp`, `gpusprite.cpp`, and `fs_gpusprite.sc`) via `BuildingClass::Lights_Dark()`, while functional production, turret, and special slots keep running and map-placed lightposts stay lit.
- **Siege truce countdown HUD**: adds `GameModes::Truce_Status` / `TruceStatusLogic::Evaluate` and `Update_Truce` (`hud.cpp`, `tactical.cpp`) in the hill-tracker strip slot, showing `CEASEFIRE` with a remaining timer (white, amber inside 60 s, flashing red/white inside 10 s) and flashing `WEAPONS FREE` for 8 seconds once the truce expires.
