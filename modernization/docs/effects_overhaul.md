# Effects overhaul: projectiles, particles, explosions

Status: first set implemented, on by default (Modern HD visual mode; the Classic 1999 mode is left untouched).
Code: `code/combatfx.h`, `code/combatfx.cpp` (new), with small hooks elsewhere.

## Existing effects (audit)

| Area | What existed | Where |
|---|---|---|
| Projectile trails | Sim `Trailer=` anims (art.ini) spawned per tick by bullets, `TrailerAnim` on anims/voxel anims | `bullet.cpp` BulletClass::AI, `anim.cpp`, `vanim.cpp` |
| Explosions | Sim anim per warhead/size (`Combat_Anim`), spot light + dynamic explosion light (glow 32..72 px) for bright warheads | `combat.cpp` Combat_Lighting, `light.cpp` Register_Explosion_Light, `tactical.cpp` glow harvest |
| Muzzle | Dynamic muzzle light (8..24 px glow, 1-2 ticks) and render-side muzzle puffs | `light.cpp` Register_Muzzle_Flash, `partsys.cpp` Spawn_Muzzle_Particulates |
| Particles | Sim ParticleSystemClass (gas/smoke/spark/railgun/fire/web); render-side VisualPuff ring (512) for dust, exhaust, rotor wash, muzzle puffs | `partsys.cpp`, `particle.cpp` |
| Damage smoke | Sim `DamageParticleSystems` (smoke and sparks) on damaged technos | `techno.cpp` |
| Debris | `DebrisTypes` voxel anims (sim) | `techno.cpp`, `vanim.cpp` |
| Smudges | Scorch/crater smudges are sim state, created by the existing anim/warhead path | `smudge.cpp` |
| Smoothing | RenderInterp lerped units, infantry and aircraft only; projectiles stepped once per tick | `renderinterp.cpp` |

No shell casings exist. Smudges were not touched: they are sim state and the existing deterministic path already lays scorch marks and craters.

## What was added

All of it is render-side: one fixed pool with its own xorshift RNG. It advances once per game frame (so it freezes while paused) and is smoothed between frames with `RenderInterp::Alpha()`. It is never saved, CRC'd or read by the sim, and never touches `Scen->RandomNumber`. The sim only *calls into* it (`Impact`/`Blast`) to record particles.

1. **Smooth projectiles.** `RenderInterp` now also tracks `RTTI_BULLET`, so shell and missile sprites/voxels glide between ticks. (`renderinterp.cpp` Is_Interpolated_Kind.) It uses the same snap rules as units: more than 1 cell per tick or a recycled ID draws at the sim position.
2. **Tracers.** Visible straight-flying shells get a short additive streak (at most 14 px) plus a 4 px hot core. Lobbed and dropped shells get only the core. Missiles get a small exhaust glow at the tail. (`combatfx.cpp` Fx_Draw_Projectiles)
3. **Missile vapour trails.** Missiles (non-arcing, ROT>0 or voxel) leave 2 pale puffs per tick (1 if the art already has a sim `Trailer=`). The puffs grow from 2 to 6 px, live about 2 s and drift with the wind. (Fx_Track_Bullets)
4. **Layered impacts** (`CombatFX::Impact`, called from `BulletClass::Detonate`). The size tier comes from the damage: 0 is below 25, 1 is below 60, 2 is below 150, 3 is anything higher.
   - A warm flash glow, 9 to 21 px over 3 ticks, only where the warhead is *not* bright (bright warheads already get the dynamic light).
   - Sparks/embers with gravity and one bounce, cooling from yellow to red: 2, 4, 6 or 9 by tier, plus 3 more for fire warheads.
   - A dust kick-up on ground hits (theatre-tinted; white on snow).
   - A shockwave ring on tier 2 and 3 only: an additive iso ring of 24 or 40 px over 6 or 8 ticks.
   - A smoke column of 0, 1, 2 or 4 staggered dark puffs that rise and drift with `[General] WindDirection` (a light NE drift if it is unset). They last about 3 to 5 s, with radius capped at 24 px.
   - **Water hits:** droplets with gravity, a ripple ring and a mist puff. No smoke or dust.
   - **Airbursts:** sparks and at most 1 puff. No dust or ring.
   - **EMP warheads:** blue crackle sparks and a blue ring only.
5. **Non-projectile blasts** (`CombatFX::Blast` from `Combat_Lighting` when not forced) cover destroyed units, buildings and laser-fence posts, crashing aircraft, bouncing debris, ion-storm strikes and trigger explosions. They use the same layers as impacts.
6. **Ambient damage** (Fx_Damage_Emitters, once per tick, on-screen and visible objects only):
   - **Smoke:** vehicles and buildings below ConditionYellow emit smoke at a rate scaled by damage and building footprint.
   - **Fire and embers:** below ConditionRed the smoke is darker and denser, with flickering fire glows (45%) and the odd ember (15%).
   - **EMP sparks:** anything with `StunDuration > 0` throws a blue spark about 30% of ticks.
   - **Exclusions:** infantry and cloaked objects are skipped.

Draw order inside `CombatFX::Render` (called in `Tactical::Render`'s foreground pass right after the glow pass, before weather):
1. Ground rings and dust.
2. Smoke.
3. Additive glows, sparks and droplets.
4. Projectile glows.

Every primitive is a clipped ellipse or streak at most 80x40 px. There is no full-screen pass.

## Budget and performance

| Constant | Value | Meaning |
|---|---|---|
| `CombatFX::POOL_MAX` (combatfx.h) | 640 | Hard particle cap; the oldest is overwritten when full |
| `FX_PIXEL_BUDGET` | 600 000 | Max smoke/dust pixels scanned per frame; extra smoke is skipped that frame |
| `FX_OPTIONAL_LOAD` | 0.75 | Above 75% pool load, trails and damage smoke stop spawning (impacts still spawn) |
| `FX_MAX_PUFF_RADIUS` / `FX_MAX_RING_RADIUS` | 24 / 40 px | Size caps |
| `FX_TRACER_MAX_PX` | 14 px | Tracer streak length cap |
| `FX_WIND_SCALE` | 0.6 | Leptons per tick per unit of the classic smoke wind table |
| `SPARKS_PER_TIER` / `SMOKE_PER_TIER` / `DUST_PER_TIER` | {2,4,6,9} / {0,1,2,4} / {1,2,3,4} | Per-tier counts |

Impacts that are off-screen or in shroud or fog spawn nothing. Catching up after a stall is capped at 3 frames. A jump of more than 30 frames (load or restart) clears the pool.

BENCH: `BENCH_COMBATFX` (bench.hh) times `CombatFX::Render`. Every 128 frames the debug log gets a line `BENCH combatfx=<mean> fxlive=<live particles> fxdropped=<overwritten since last line>` (gscreen.cpp), next to the existing BENCH line. Not benchmarked in-game yet. The user asks to be consulted before each benchmark batch.

## Tuning: where to look

- Colours, lifetimes and speeds: `CombatFX::Impact` (impacts), `Fx_Track_Bullets` (vapour), `Fx_Damage_Emitters` (damage), `Fx_Draw_Projectiles` (tracers). All are in `code/combatfx.cpp`.
- Tier thresholds: `Fx_Tier`.
- Smoke look: `Fx_Smoke` (start and end radius, drag 0.97, rise drag 0.99) and the fade curve in `Fx_Draw_Particle`.
- To make effects smaller everywhere, lower `FX_MAX_PUFF_RADIUS` and the per-tier tables.

## Status of the proposals below (2026-11-16)

In the GPU world view (the default) proposal 1 (particles on the GPU) and the shockwave half of proposal 3 are built: see gpu_combat_effects.md sections 6, 13 and 20. Heat shimmer exists (section 13.4) and explosions now also have a shock ring that bends the picture behind it, a glow round the fireball, a ground glow, an extra flash light and glowing kill debris (section 20). Proposal 2 (bloom) is not a separate pass: the simulated HDR of the light pass blooms the flash lights where several overlap (gpu_lighting.md section 10), and the explosion lights feed it. Proposal 5 (debris) is built for kills as glowing streaks only, not as solid shards. The classic view keeps this document's CPU effects only.

## Further proposals (ranked, not implemented)

1. **Move cosmetic particles to the GPU.** Upload the pool once per frame as an instanced quad buffer to the bgfx present pass (it already draws cloud shadows there). This frees the CPU of the per-pixel blending entirely and allows thousands of particles, soft textures and real alpha. It is the biggest perf and quality win, since the composite is already uploaded.
2. **Bloom on the present pass.** Threshold, half-res blur and add, in the bgfx shader on the composite texture. It gives all glows, explosions, tracers, lasers and Tiberium a modern look without touching the CPU. Must keep the cost on the GPU and stay subtle; the user dislikes oversized overlays.
3. **Heat shimmer and shockwave distortion.** Use a GPU displacement in the present pass at the positions of recent large blasts (pass 4 to 8 points as uniforms). Purely cosmetic and cheap on the GPU; impossible to do sensibly on the CPU.
4. **Textured smoke.** Swap the soft ellipses for 2-3 baked noise sprites (rotated per puff) for fluffier smoke. CPU-feasible at the current sizes.
5. **Debris chunks.** Add small cosmetic voxel-free debris shards (dark pixels with gravity and bounce) for vehicle deaths, alongside the sim `DebrisTypes`.
6. **Burning ground decals.** Add a short-lived, render-only glowing ember patch after fire warheads. Sim smudges stay as they are.
7. **Shell casings.** Cartridges ejected from Mammoth/Titan cannons and the Wolverine/Jugg fire coords. Low value at TS zoom.
8. **Per-weapon art keys.** Let `art.ini` override tracer colour and trail type, e.g. `TracerColor=` and `VapourTrail=yes`, instead of the current heuristics (ROT/IsVoxel/IsArcing).
9. **Weather coupling.** Use a stronger wind drift during ion storms, and have rain shorten smoke lifetime.

## Research notes

- RA2/YR use `Trailer=`/`TrailerSeperation` anims, `DamageParticleSystems` and `DamageSmokeOffset` for smoke off damaged objects, and layered `AnimList` explosions. Phobos/Vinifera extend these with laser and particle trails and with smoke trails that linger and fade.
- C&C3 layers each blast: a flash, an expanding shockwave ring on big blasts, sparks with gravity, and a dark smoke column that drifts. That layering is the model used here, scaled to TS pixel sizes.
- Sources: modenc DamageParticleSystems and Trailer pages, Phobos "What's New", Vinifera feature list.
