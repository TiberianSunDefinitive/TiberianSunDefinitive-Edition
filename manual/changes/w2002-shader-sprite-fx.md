---
title: Procedural shader replacements for combat, water, smoke, drop-pod, and ambient sprites
category: feature
release: 26.12.8
targets:
  - type: system
    id: gpu-world-view
    effect: changed
---

Replaces the remaining legacy 2D effect sprites and 1-pixel spark plots in the GPU world view with procedural shader shapes (`GPU_CFX_SHARD`, `GPU_CFX_GLINT`, `GPU_CFX_SPLASH` in `gpucfx.h` and `fs_cfx.sc`) driven strictly on game time (`RenderInterp::Game_Seconds()`, `SpriteReplace::Game_Elapsed_Seconds`, `SpriteReplace::Anim_Progress`):

- **Sparks, projectiles, and muzzle flashes**: draws `BEHAVIOR_SPARK` particles as velocity-stretched hot tracer streaks and glow (`Spark_Particle`), adds shader missile, shell, and shard visuals with continuous ribbons for Dragon/AA/Firehawk/Multi/Chem missiles, `120MM`/`Cannon`/`Cannon2` shells, `DogShard`/`CRYSTAL4` shards, `TORPEDO.SHP` plasma bolts, and `PULSBALL.SHP` crackling orbs while replacing discrete smoke trailers (`Tracks_Bullet_Trailer`), and routes all weapon firing flashes (including 8-way `MGUN`) through the directional shader muzzle flash.
- **Smoke, splashes, wakes, shields, drop pods, and ambient FX**: replaces `SMOKEY`/`SMOKEY2`, `SGRYSMK1`, `STEAMPUF`, `SMOKLAND`, and `METSTRAL`/`METLTRAL` puffs; `SplashList`/`H2O_EXP1..3` plumes and `Wake`/`WAKE1`/`WAKE2` surface rings; Firestorm curtain/air/ground shields (`GAFSDF_A`, `FSIDLE`, `FSGRND`, `FSAIR`), Ion (`IONBEAM`, `RING1`), EMP (`PULSEFX1`/`2`, `MEMPFX`, `EMP_FX01`), and `PULSBALL` charge sprites; descending drop-pod contrails, bow shocks, touchdown flashes, and `PODRING`/`CLDRNG*`/`DROPEXP`/`DROPPOD*` rings; and `TWINKLE1..3`, `TREESPRD`, `VEINATAC`, and `HARVESTR.SHP` scoop overlays. Underlying simulation animations continue running identically for saves and multiplayer sync.
