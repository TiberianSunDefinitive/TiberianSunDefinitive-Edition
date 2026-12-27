# GPU world view: combat effects layer (2026-11-15)

GPU world view only (the default). The view-off path is untouched apart from four render-only
hooks that return immediately when the view is off (listed in section 9). Nothing was launched
or seen: everything here is by reading the code and the build. All look values live in
`code/shaderfx.h` (namespace `ShaderFxLook`, one block per group); budgets and the shared
primitive limits in `code/gpucfx.h`.

## 1. Survey: how each effect was produced and what the GPU view did with it

| Effect | Produced today by | Hangs on (simulation) | GPU view before this round |
|---|---|---|---|
| Laser turret, Obelisk, FS lasers | `LaserDrawClass` lines (laser.cpp) + `WaveClass` WAVE_LASER / WAVE_BIG_LASER red gain (wave.cpp) + DLIGHT_LASER end lights | `TechnoClass::Laser_Zap` (weapon IsLaser; LaserDuration frames) | AA overlay lines in the interface layer (drawn after the shroud, no depth), scene gain span, FLASH lights at both ends |
| Railgun (Ghost Stalker LtRail, Mammoth Mk II MechRailgun) | Railgun particle system (partsys.cpp Railgun_AI: spiral of BEHAVIOR_RAILGUN particles) + a fading `LaserDrawClass` core | weapon IsRailgun, AttachedParticleSystem Small/LargeRailgunSys | particles as one-pixel quads (WORLD list), core as overlay line |
| Disruptor (SonicZap) | `WaveClass` WAVE_SONIC (pixel displacement) | weapon IsSonic | scene-pass displacement (`Draw_Sonic_Gpu`), FLASH glows along the wave |
| Plasma (Banshee Proton/ProtonTorpedo, Cyborg Commando CyCannon/ProtonBlast) | bullet sprite art; CombatFX tracer streak + glow | BulletClass of those types | sprite + CombatFX streak (LIGHT list) |
| Firestorm wall | wall section sprite animation + transient glow | building IsFirestormWall, House->FirestormDefenseActivated | sprite + FLASH light |
| Laser fence | fence section art + glow | building IsLaserFence, IsOn, powered, LaserFenceFrame < 8 | sprite + FLASH light |
| Muzzle flash | weapon Anim (GUNFIRE, MGUN-xx sprite anims) + DLIGHT_MUZZLE light + `Spawn_Muzzle_Particulates` visual puffs | `TechnoClass::Fire_At` | sprite + FLASH light + soft ellipse puffs |
| Bullet tracers | CombatFX streak for visible non-arcing shells only; instant-hit guns (Projectile=Invisible: Vulcan, rifles, 120mm) had none | bullets | LIGHT list streaks |
| Barrel smoke | the muzzle puffs above (all weapons alike) | Fire_At | soft ellipses |
| Hit feedback on vehicles/structures | none (CombatFX::Impact sparks/dust/smoke at every detonation point) | bullet detonation | CombatFX shapes |
| Damaged-unit smoke, fire flicker, embers, explosion sparks | CombatFX pool (combatfx.cpp, own render RNG) | object health, Impact/Blast | soft ellipses, 1 px lines |
| Burning buildings, smoke systems | particle systems (BEHAVIOR_SMOKE particles, sprite art) and fire anims (sprites) | particle systems | sprite records |
| Blood | infantry death animation frames (art) | infantry death | sprites |
| Aircraft engines | no engine effect existed; Orca fans / rotors are the rotor blur discs (aircraft.cpp, fixed yesterday, kept) | aircraft | - |
| Tiberium particles | spores (ion.cpp weather layer, 1 in 8 cells, already GPU), field haze, Tiberium WORLD lights | Tiberium overlay | GPU weather layer, haze, light pass |
| Tiberium / toxic gas | BEHAVIOR_GAS / WEAKGAS particles (sprite art; each damages its own cell while StateAI <= FinalDamageState) | gas particle systems (veinholes, chem / gas weapons) | sprite records |

## 2. The shared layer (gpucfx.h / gpucfx.cpp, shaders vs_cfx.sc, fs_cfx.sc, varying_cfx.def.sc)

- One quad per effect, 18 floats per vertex (position; local xy + p0 p1; kind, seed, age, clock;
  depth offset + p2 p3 p4; rgba). 15 procedural kinds in `fs_cfx.sc`: laser beam, rail core, sonic
  band, curtain, muzzle flash, tracer, smoke puff, glow dot, gas cloud, stain, plasma bolt, heat
  trail, spray, mote, ring. Only hash value noise, no textures (the world depth for the test).
- Three lists, recorded per rendered frame, cleared by `GpuPost_Begin_Overlay_Frame`, drawn by
  every present at gpupost's own points (one-line hooks in gpupost.cpp):
  GROUND (world target, before the sprites: blood stains), WORLD (world target after the sprites,
  graded with the world: smoke, gas, blood spray), LIGHT (scene after the weather and the FLASH
  resolve, under the shroud and every interface layer: beams, flashes, tracers, sparks, glows,
  heat trails, motes). Draw order read in bgfxbackend.cpp `Submit_World_Interface`: FLASH/HDR
  resolve, `GpuPost_Submit_Light_Fx` (our LIGHT list at its end), then `Submit_Shroud_Overlay`,
  then the interface sprite layer, overlay lines and the keyed composite. So no effect is drawn
  over health bars, text, sidebar, selection boxes, order lines, range rings or hidden-object
  outlines, and the shroud covers effects.
- Depth: an effect's depth at a pixel is 0x8000 - row + offset, offset = -Z_Lepton_To_Pixel(Z) -
  bias, the CPU depth-line convention (laser.cpp) moved into the terrain pass's domain. WORLD and
  GROUND use the hardware test, LIGHT the shader test against the world depth (as fs_worldfx).
- Lifetime: everything (positions, ages, the clock) is in the vertices when the frame finishes
  recording; nothing reads game data at present time. Clock = (Frame + render interpolation) / 15 s,
  so a paused game holds still. Events (shots, hits, kills) remember the game frame they happened
  on; every look is a pure function of that age.
- No new views. No new textures except a 1x1 R32F dummy. Program created on the first GPU world
  view frame, destroyed by `GpuPost_Shutdown`.
- Budget: `GPU_CFX_MAX_QUADS` 12000 quads a frame over all lists; past it, effects are dropped
  (counted by `GpuCfx_Take_Dropped`). Per-group caps below.

## 3. Rules kept

- Render-only: the simulation calls only record (`Weapon_Fired`, `Hit_Prepare`/`Object_Hit`,
  `LaserDrawClass::FxStyle` is a new render-only byte, never saved). No simulation random numbers:
  variation is `ShaderFX::Hash` of ids, frames and cells. Damage, range, timing untouched.
  `Explosion_Damage` now keeps Take_Damage's return value (read only).
- Visibility: everything checks `Visible()` (in the local radar, mapped unless observing or
  debugging, not fogged when fog is on: the light gather's own rules) at its own point each frame;
  object effects also require `Visual_Character() != VISUAL_HIDDEN` (cloaked, stealth-generator
  hidden). Hits capture visibility before the damage. Beam lights are added only at visible points.
- Gameplay objects: the Firestorm curtain covers the wall's own cell exactly while the wall's
  house has Firestorm on; gas clouds are drawn at the gas particle's own position for its whole
  life (one cell diamond, the cell it damages) and never fainter than 0.30 while it still damages.
- On by default, no switches or INI keys.

## 4. Group A: beams (done)

- Lasers (`ShaderFX::Laser`, from `LaserDrawClass::Draw_It`): weapon lasers (Laser_Zap) and
  railgun cores are tagged `FxStyle`; on GPU frames their old lines are skipped and a beam shader
  is drawn instead: Gaussian white-hot core, exponential coloured glow, length-wise flicker (noise
  plus a travelling sine), soft 1.5 px ends, a brief hot spot at the emitter for the first 35% of
  life. Full strength for the first 55% of the draw's life, then a squared fade. Colour =
  LaserInnerColor normalised, lightened 12%. Obelisk-class (IsBigLaser) wider. The laser wave's red
  gain (wave.cpp `Draw_Laser_Gpu`) is replaced by the beam glow. Ion storm bolts: see below. FLASH lights every 1.5 cells along the beam (at most 6), reach 200 leptons,
  strength 0.30 x fade (the HDR/bloom take them like any flash).
- Railguns: core thin and sharp (0.6 px), fading from 25% of life; the coil is the railgun
  system's own particles (positions and lives from the simulation), each now a soft 1.6 px glow in
  the LIGHT list instead of one pixel, so the spiral lingers and fades as the particles do. Lights
  along the core as for lasers (x1.1).
- The Disruptor refracts the scene beneath overlapping blue-white pulses. The LIGHT pass draws
  the visible span of the wave, widening from a 6.5 px radius at the muzzle to 12.5 px at the
  target. Rounded fronts travel at 98 px/s, 28 px apart. The muzzle flares on firing and the
  target lights up when the front arrives. The trailing edge recedes with the wave's own fade.
  Firestorm generator coils still use the narrow band with zero pulse spacing.
- Plasma bolts (bullet type name contains "Proton"): a pulsing halo and soft tail round the
  bullet art (augments it; the art stays; CombatFX's own streak for these is skipped).
- Firestorm: an upright shimmering curtain (52 x 58 px) over each active wall cell, brightest at
  the base, rising noise streaks; the sprite animation stays (augments). The curtain is blue
  (0.28, 0.58, 1.0, strength 0.46, `CURTAIN_R/G/B` in `shaderfx.h`), pale blue-white at the base
  with a faint violet crest; the wall's flash glow is the same blue in the GPU view (the classic view keeps its orange glow). The wall and FSIDLE sprite
  art is still red-orange (no sprite recolour yet).
- Laser fences: a soft glow line across each active section's cell along its axis, 72 leptons up, with a wider halo beam (glow x2.2, strength 0.18) and flicker 0.30. Sections of one run share a flicker seed (the run's row or column). A blue floor glow (40x14 px, 0.22) sits under each section on the ground list, and a section sparks with chance 0.04 per 4 game frames. Powered posts get an orb 44 leptons up (9 px, pulsing, x1.4 while connected). Active sections (every second one by cell parity) and powered posts add a blue-white spill light (reach 1.6 cells, 0.07; `SPILL_FENCE*` in `gpumaterial.h`), counted in `SPILL_MAX`. The fence sprite itself is not made emissive yet. Values: `ShaderFxLook::Beam::FENCE_*`.

- Ion storm lightning (FX_LIGHTNING, 2026-11-15): `IonStormClass::Lightning_Bolt` still creates its
  ~133 `LaserDrawClass` segments with the same random draws; when the GPU world view is recording it
  sets `FxStyle = FX_LIGHTNING` and `FxAnchor` (the strike point) on each segment and skips the
  per-segment CPU laser glows. `ShaderFX::Laser` draws each segment as a beam (core 1.6 px, glow
  7 px, flicker 0.6, strength 0.7, i.e. shaded down from the weapon laser's 0.95) in the LIGHT
  list, which is drawn before the shroud, so unexplored cells clip the bolt per pixel; the old
  lines sat in the interface layer above the shroud. Visibility follows the strike point
  (mapped, in local radar, not fogged). The legacy blink dims a segment to 55% instead of
  hiding it. Segments have their own cap of 600 a frame (`MAX_BOLT_SEGMENTS`), outside the 160
  beam cap. Lights: one FLASH light at the strike (strength 0.55, reach 4 cells) and a 25% one on
  every 12th segment (chosen by a hash of its end point), both fading over the 10-frame life;
  the screen flash (`Weather_Flash`) is unchanged. In the classic view the bolt is unchanged.
- Ion cannon strike (2026-11-15): `Draw_Ion_Blasts` in shaderfx.cpp reads every `IonBlastClass` through the
  read-only `IonBlastClass::Fetch_Render_State` (landing point, age 0..79) and draws pure functions of the age; the
  sim side of the blast (damage on frame 0, shockwave, unit rocking, `Map.ScreenY`) is untouched and the sprite
  animations stay as the base layer. Nothing draws on a cell the player cannot see. Layers: (1) a column from above
  the view (2400 px) falling to the ground over 3 frames, half width 4 px growing to 28 px, thinning to 10 px by
  frame 25 and gone by 45, as two BEAM shapes (blue-violet glow, white core) in the LIGHT list so the shroud clips
  it, depth-tested as an upright object at the strike cell; (2) a hot centre GLOW 4 cells wide, rising over 3 frames
  and gone by 20; (3) two ground-projected RING shock rings (14 cells over 30 frames, then 10 cells over 40 frames
  starting at frame 6); (4) a STAIN scorch in the GROUND list, 2.6 cells, in by frame 3, fading from frame 45 and
  gone at 78 (the blast object dies at 79, so the scorch cannot outlast it); (5) FLASH lights, 6 cells at the
  ground and two 4-cell lights 700 and 1400 leptons up the column, full to frame 4 then falling over 30 frames
  (squared), which feed the HDR energy and bloom chain. Values: `ShaderFxLook::Ion`. Not done: the screen shake
  (the GPU view is placed unshaken, and offsetting its rect would misalign the shroud, cloud and light views and
  the mouse mapping), a render-only whole-view flash, an HDR gain raise, and a true pre-impact charge-up (needs a
  sim delay). The sprite beam is not suppressed.

Values: `ShaderFxLook::Beam`. Budgets: 160 beams/waves (bolt segments counted apart) and 256 curtain or fence cells a
frame. Cost estimate (heavy fight, 30 beams, 100 wall cells on screen): 0.05-0.15 ms GPU (thin
quads; curtains are the bulk: 100 x 52 x 58 px with 3 noise octaves twice, about 0.6 Mpix).
Nothing when absent.

## 5. Group B: gunfire (done)

`TechnoClass::Fire_At` calls `ShaderFX::Weapon_Fired` after the shot; for the classes it draws it
returns true and the old muzzle puffs (`Spawn_Muzzle_Particulates`) are not spawned. Classes from
the rules data: beams, flamers, spark weapons, plasma and bombs: none (old puffs stay); missile
(projectile ROT > 0, visible); lobbed (IsArcing / IsLobber); cannon (visible shell, or instant-hit
with damage >= 40, infantry >= 60); machine gun (instant-hit, vehicle/structure); rifle (instant-hit,
infantry).

- Muzzle flash: augments the weapon's sprite animation (kept): a hot core plus a forward cone of
  short tongues, along the screen direction to the target, colour and size by class (rifle 7 px /
  1.6 frames ... artillery 17 px / 3 frames; cannon size grows with damage to 120mm). The ground is
  lit by the existing DLIGHT_MUZZLE FLASH light (not added again).
- Tracers (rifle and MG only, never graded): a 15 px streak travelling the firing line at 1100
  leptons per game frame, fading after reaching the target. Rifle shots 30% chance, MG 85%, and a
  second slightly spread tracer when ROF <= 30 (Classic Vulcan tower 26). Strength 0.45 + 0.35 x
  clamp(damage / 40).
- Stream (MG with ROF <= `STREAM_ROF` 10; in practice the Definitive Vulcan tower, ROF 6): each shot
  repeats its muzzle flash and one tracer `STREAM_PULSES` (3) times, spaced (ROF + 2) / 3 game frames
  (2.67), which spans the mean 7.67-frame gap to the next volley. With both barrels that is a flash
  and tracer at each barrel about every 2.7 frames. Tracer strength is fixed at 0.625 (the old
  18-damage Vulcan's 0.61) so the 5-damage shots do not dim. The weapon's MGUN sprite animation and
  the DLIGHT muzzle light still follow the real shots. The classic CPU view has no stream.
  The pulses are for buildings only. A vehicle MG at that ROF already fires at its gun's cadence (the
  Definitive Nod Attack Buggy, ROF 3, a shot every 3-5 frames, `audit_gameplay_balance.md` 4.7): each
  shot draws one flash and always one tracer at the fixed 0.625 strength. At 2 damage the buggy's
  `RaiderCannon` is classed as MG; the 40-damage Classic one is still drawn as an instant-hit cannon.
- Barrel smoke (cannon, artillery; 2 lighter puffs for missiles): 3-5 puffs pushed down the barrel
  line, rising 26 leptons/s, drifting with the director's wind (ion.h `Render_Wind`), radius
  2.5 -> 6..11 px, life 1.1-1.6 s, warm under-glow in the first 0.2 s.

Values: `ShaderFxLook::Gun`. Budgets: 512 remembered shots, 160 flashes, 240 tracers (shared with
sparks of group C), 420 puffs a frame. Cost estimate (100-unit fight): 0.1-0.25 ms GPU (puffs are
the bulk: 420 x ~200 px x 3 noise octaves); CPU < 0.1 ms. Nothing when no shot is in flight.

## 6. Group C: impacts and kills (done, heat shimmer left out)

- CombatFX's own particles (impact sparks, embers, EMP crackle, dust, smoke columns, damaged-unit
  smoke and fire flicker, projectile glows) keep their pool, positions, lives, budget and draw
  order; on GPU frames they are drawn by the shader kinds: puffs noise-shaded (lighter undersides
  darker, warm under-glow for fresh fire smoke), glows hot-cored, sparks as glowing streaks.
  Seeds from the pool slot (stable per particle).
- Hit feedback (`Hit_Prepare` / `Object_Hit` round Take_Damage in Explosion_Damage): on vehicles,
  aircraft and structures that took damage, at the point of the object facing the blast (within
  0.8 of its size, a little up its side): a 2-frame white impact flash and a hot spot that cools
  over 12 frames (orange to red, radius by damage tier). The object never moves. Sparks are
  CombatFX's (not doubled).
- Smoke particle systems (BEHAVIOR_SMOKE: burning buildings, smoking units) are drawn as shader
  puffs at the particle's position for its life (sprite skipped).
- Infantry kills: a short dark-red spray during the death animation's first 5 frames and a ground
  stain fading in over 0.4 s and out over the second half of 9 s. Fire or EMP kills: none (the
  burn death art shows). Cyborgs (InfantryTypeClass IsCyborg): a blue-white flash and 6 spark
  streaks instead of blood.

Values: `ShaderFxLook::Impact`, `ShaderFxLook::Tib` (smoke particles). Budgets: 384 remembered
hits/kills, 200 drawn, 300 clouds. Cost estimate: 0.1-0.3 ms GPU in a heavy fight (CombatFX already
capped at 640 particles and a 600k pixel budget). Left out: heat shimmer over fire (needs a scene
displacement kind in fs_worldfx_scene.sc; not added this round); lit-by-light-pass smoke is
partial: WORLD-list smoke is under the light pass and the grade, but the light pass treats it as
the ground behind it; smoke casts no light.

## 7. Group D: aircraft heat trails (done, shimmer left out)

Orca family (two exhausts at the fan hubs), transport and carryall (one, aft), Banshee (one, cool
cyan, stronger): a soft additive heat trail behind each exhaust, length 6 -> 30 px and strength
with speed (position change per game frame; full at 40 leptons/frame), rippling, plus a small hot
spot at the exhaust. In flight only; nothing for hidden aircraft or under shroud/fog. No fixed
engine effect existed to replace (the Orca fans and rotors are the rotor blur discs, kept as
asked); the user's "replaces fixed effects" therefore replaced nothing. Values:
`ShaderFxLook::Air`. Budget 96 trails. Cost under 0.03 ms. Left out: true heat distortion (same
reason as group C).

## 8. Group E: Tiberium (done)

- Motes: tactical.cpp's existing Tiberium scan (every mapped Tiberium cell in view) calls
  `ShaderFX::Tiberium_Cell`; each cell gives 0-2 slow rising motes by its growth stage (chance 0.55
  x richness, a second above 0.85), cycle 4-6 s, rising 150 leptons, a new spot each cycle, green /
  blue / red by species, twinkling, nothing under fog. The existing spores, haze and Tiberium lights
  are unchanged. Budget 800 motes (about 3 pixels each: under 0.02 ms).
- Sparks (tibfx-1602): one slot per Tiberium cell and two per glowing plant (`ShaderFX::Tiberium_Plant`), each on its
  own 7 to 11 s cycle (`tibglow.h Spark_Slot`). A cycle sparks with chance 0.75 x growth^2 x (0.2 by day .. 1 at night)
  (a plant 2.5 x its weight / 256); the spark lives 1.05 to 1.95 s, leaves the crystals 28 leptons up (a plant's crown 70),
  rises 70 leptons, lights in the first 12 percent and fades after, and is drawn as a pale upright streak (mote kind, 1.2
  x 3.6 px at 1080p, 55 percent toward white). Bound 2400 a frame (`ShaderFxLook::Tib SPARK_*`). Game time, no
  simulation random numbers, nothing under fog or shroud.
- Field crystals (tibfx-1602): Tiberium overlays carry the flora sprite effect in its field form (pod 3,
  `SpriteFx_Tag_Tiberium_Field`); `fs_gpusprite.sc Fx_Field_Crystal` pales the remap-ramp crystal pixels toward their own
  peak (more on lit facets), leans green to mint and blue to ice, deepens dark facets a little and takes the lightest
  facets toward white at night. Tiberium plants' crystal and pod pixels shimmer in 2 x 2 blocks (`Fx_Flora_Colour`).
- Gas clouds: BEHAVIOR_GAS / WEAKGAS particles drawn as a soft cloud with two noise layers
  drifting apart, covering the particle's cell diamond (54 x 30 px), its type's first colour (or
  toxic green), for the particle's whole life, never under 0.30 while it can damage (sprite
  skipped). Budget 300 clouds; past it the sprite draws as before. Cost estimate for a chemical
  barrage with 100 clouds: 0.1 ms.

## 9. Files and hooks

New: code/gpucfx.h, gpucfx.cpp, shaderfx.h, shaderfx.cpp, shaders/vs_cfx.sc, fs_cfx.sc,
varying_cfx.def.sc. Changed (each a small hook): gpupost.cpp (begin, three submits, shutdown),
laser.h (FxStyle), laser.cpp, techno.cpp (Laser_Zap tag, Fire_At hook), partsys.cpp (rail tag),
wave.cpp (laser wave skip), particle.cpp (rail coil, gas/smoke clouds), combat.cpp (hit hook),
combatfx.cpp (shader kinds, plasma skip, Clear, Render call), tactical.cpp (Add_Lights before
GpuLight_End_Frame, Tiberium hook), bgfxbackend.cpp (1:1 present), CMakeLists.txt,
tools/build_shaders.ps1.

View-off path: `Weapon_Fired`, `Hit_Prepare`, `Tiberium_Cell`, `Laser`, `Particle_Cloud`,
`Rail_Particle` return at once when `GpuCfx_Recording()` is false; the muzzle puffs are then
spawned as before.

## 10. Group F: texture filtering (assessment, one fix)

| Where | Scale / alignment | Filter | Risk | Action |
|---|---|---|---|---|
| Sprite atlas, true-colour atlas, voxel twins (fs_gpusprite) | 1:1, integer texel fetch (floor + 0.5) | point | none; no atlas bleed possible | none |
| Terrain tile atlas, light atlas (fs_gputerrain) | 1:1 | point, clamp | none | none |
| World target into the scene (Submit_World_View) | 1:1 | point | none | none |
| Unit shadows from lights (fs_worldlight Atlas_Cover) | projected, fractional positions | point, integer fetch, bounded to the image rect | stair-stepped outline when magnified by projection; softened by CAST_SOFT_PX blur; no bleed | none |
| Weather depth, light depth, scene copies, maps, wave table | 1:1 | point | none | none |
| Water field, Tiberium field, occluder map, haze grid, bloom chain, shroud mask (+ B-spline in shader), cloud noise (wrap) | low-res fields magnified | bilinear | intended smoothness | none |
| Camera zoom (VIEW_ZOOM) | 1x to 4x, fractional; src = full / zoom as a float rectangle at a fractional offset inside the drawn view | point at a whole factor on whole source pixels; otherwise fs_present_sharp with `u_sharpClamp` keeping the taps on the source pixels the shown part touches | none at whole factors (the source width is exact now, no doubled column); a fractional factor is a little softer, one blend band per art pixel | done (j22-zoom, `audit_gui_hud_ux.md` "Camera zoom") |
| Prescale (window larger than the frame) | integer point prescale then bilinear down | point then bilinear | kept for LINEAR; ScaleMode=PixelArt no longer uses it for non-integer fits | none |
| Final present, window = frame (native 4K) | 1:1 | was bilinear (clamp) | exact only while the quad sits on the pixel grid; any half-pixel offset would blur the whole frame | fixed: point when 1:1 on GPU world view frames (view-off unchanged) |
| Final present, PixelArt, non-integer upscale (e.g. 2560x1440 frame in a 3440x1440 window) | frame straight to the window | fs_present_sharp: bilinear with the sample position snapped so each texel is flat and blends over one output pixel at its border (u_sharp = frame size and output pixels per texel) | none | done; both visual modes. Whole multiples are point, 1:1 and downscales are unchanged. ScaleMode=NearestNeighbor now point-samples in the modern branch too (it was ignored there); LINEAR keeps prescale + bilinear |
| Combat effects (this round) | procedural, float positions | none (no texture) | none | - |

No sub-pixel scroll exists in the GPU view (sprite records are whole pixels); smoothed movement
is whole-pixel. No half-pixel offsets found (D3D11/12 pixel and texel centres agree; the integer
fetches add 0.5 explicitly).

## 11. Verified by reading versus on screen

By reading: draw order (no effect over the interface or the shroud), visibility tests, render-only
hooks, budgets, the depth convention, lifetimes. Only on screen: every look (sizes, colours,
strengths, whether beams read as light, whether the curtain and fence line sit on the art,
blood restraint, mote density), whether the depth bias hides effects behind the right objects,
the actual cost. Nothing has been run.

## 12. Limits and left out

- Heat shimmer (fire, engines) and a separate disruptor distortion: not done (scene-pass kind
  needed in gpupost / fs_worldfx_scene.sc, a shared file).
- Laser fence beam height and the Firestorm curtain size are guesses against the art.
- Hit points are on the object's side facing the blast, not the exact voxel surface.
- Smoke does not occlude light; effects are not lit per pixel by the light pass (WORLD list effects
  get the grade; LIGHT list effects are emissive).
- Camera zoom: sharp bilinear at fractional factors, point at whole ones (j22-zoom).
- The weapon class split uses damage thresholds and projectile flags from the rules data; a
  modded weapon may fall in an unexpected class.


## 13. Follow-up round (2026-11-15, later): Orca jets, hover cushion, vehicle dust, heat shimmer

Same rules as above. Values: `shaderfx.h` namespaces `Jet`, `Cushion`, `Dust`, `Heat`. New fs_cfx.sc
kinds 15 (jet) and 16 (air cushion); new scene-pass kind 5 (heat shimmer) in fs_worldfx_scene.sc
with `GpuPost_Fx_Scene_Heat` in gpupost.h/.cpp (the stealth, camouflage and wave kinds untouched).
Nothing launched or seen.

### 13.1 Orca jets (replace the Orca fan discs)

- What is replaced: aircraft.cpp `Draw_Rotors` draws `Draw_Rotor_Blur_Disc` at two side hubs for
  the aircraft its `is_orca` test picks: not dual-rotor (Orca transport, transport, carryall, art
  named CARRY or ORCATRAN) and (HeapID ORCA or ORCAB, or art named ORCA without a rotor, e.g. the
  Orca fighter). In the GPU view those discs are no longer drawn (`ShaderFX::Replaces_Orca_Fans`,
  same test copied in `Is_Orca_Fan`); the Harpy's main rotor is drawn as before. View off:
  unchanged.
- The Orca Transport (`ORCATRAN`, since g22) and the Carryall (`TRNSPORT`, since h22, 2026-11-20)
  draw no rotor. Both are four-turbine craft. In the modern visual mode `Draw_Rotors` returns for
  every dual-rotor type (HeapID `ORCATRAN` or `TRNSPORT`, `IsCarryall`, art named CARRY or
  ORCATRAN) before the RROTOR.SHP shapes and blur discs. The classic visual mode keeps the original
  path: RROTOR.SHP only for art `Rotors=yes`, which no stock aircraft sets, so neither transport
  shows a rotor there either. Their rotor wash dust and exhaust trail stay.
- Rotors now: Harpy (`APACHE`, `BSHESEED`) procedural main rotor; Orca Fighter, Orca Bomber,
  Orca Strike fan discs (shader jets in the GPU view); Orca Transport, Carryall, Banshee (`SCRIN`,
  `BSHESTRK`), Dropship, Drop Pod none.
- The voxels have no blades. TRNSPORT.VXL has four ring ducts with solid fan faces and hubs (duct
  layers z 10 to 14); ORCATRAN.VXL has four open ring ducts with a hub disc on top (z 5 to 9).
  Layer slices: `_triage/done/h22-turbines-ducts.png`.
- Transport duct jets (GPU view): the Orca jet below, drawn at the four duct centres of each model
  (`Lift_Ducts` in shaderfx.cpp, `Jet::ORCATRAN_*` and `Jet::CARRYALL_*` in shaderfx.h). Positions
  were measured on the stock voxels with their HVA offsets (1 voxel = 7.54 leptons; height in
  pixels = duct bottom height x 0.866), averaged over left and right:

  | Type | Fore ducts | Aft ducts | Duct bottom |
  |---|---|---|---|
  | Orca Transport | 190 ahead, 75 to each side | 157 behind, 109 to each side | 5.8 px up |
  | Carryall | 125 ahead, 78 to each side | 118 behind, 98 to each side | 8.3 px up |

  Length, width, colour and strength are the Orca's `Jet` values. Types matched by art name first
  (ORCATRAN; TRNSPORT or CARRY), then HeapID or `IsCarryall`; a mod carryall with other art uses
  the Carryall layout.
- The jet: one thrust plume per hub (72 leptons to each side, 5 px up, where the discs were),
  hot white nozzle spot, plume widening and cooling, flickering. Points straight down while
  hovering and leans aft with speed (tilt 0.9 x speed share). Length 7 px hovering, +8 at full
  speed (40 leptons/frame), +6 climbing or descending at 10 leptons/frame; strength 0.50 + 0.25 +
  0.20 likewise. Off when landed (height 0). It sits on the heat trail added earlier.
- Cost estimate: 2 small quads per Orca, 4 per transport: negligible.

### 13.2 Hover air cushion (replaces hoverfx.cpp's ground effect)

- Every unit with the hover locomotor (unit.cpp draws the effect; not edited): the caller, its
  strength (lift squared: full at hover height, fading as the craft settles, nothing at rest) and
  its water / moving / facing flags are unchanged; hoverfx.cpp hands them to
  `ShaderFX::Hover_Cushion` on GPU frames instead of drawing its blobs, rings and puffs.
- One GROUND-list quad under the hull: a darkened flattened patch, a ring of pushed air with
  dust streaming outward (pale sand) or spray with outward ripples on water (blue-white),
  pulsing with the lift fans; radius 24 px (2:1) at full lift down to 70% as it settles, set 5 px
  aft while moving; strength 0.55 land / 0.65 water x the caller's strength. The water field was
  not used (not cheaply reachable from here). Cost: one quad per hover unit.

### 13.3 Dust trails of light vehicles

- Rule (rules data): SpeedType Wheel = 1.0; SpeedType Track with MaxSpeed >= 6 = 0.55; harvesters
  (IsToHarvest) = 0.25; everything else none (slower tracked vehicles, walkers with SpeedType
  Foot, hover, amphibious, aircraft).
- Ground: land types Clear, Rough, Beach, Tiberium, Weeds raise dust; Road (pavement), Water, Rock,
  Ice, Railroad, Tunnel, Wall do not. None while `Render_Surface_State` wetness >= 0.25. Snow
  theatre: the same ground gives a faint white spray at half strength.
- Once per game frame each such vehicle moving faster than 3 leptons/frame (seen, not hidden, on
  ground at most 16 leptons below it) leaves a puff every second frame behind one side, alternating
  (70 leptons back, 40 to the side). Puffs grow 3 -> 9 px, drift with the director's wind (30
  leptons/s), live 0.9 s, strength 0.26 x class x speed share (full at 24 leptons/frame).
- Budget: 768 puffs alive (ring), 640 drawn. A 100-vehicle column of buggies emits about 50 puffs
  a game frame, about 680 alive: capped. Cost estimate under 0.1 ms GPU.

### 13.4 Heat shimmer

- Scene-pass kind 5: inside an ellipse the picture after the sprites is re-read from the existing
  post-sprite copy, shifted by at most 3 whole pixels (rising sine waver, falling off to the rim),
  depth-tested at the source's own depth so buildings in front are not bent. The scene pass runs
  before the grade, the shroud and every interface layer, so the interface is never distorted.
- Shroud: a shimmer is only drawn when its source and four points 160 leptons round it are all
  seen (local radar, mapped, not fogged): nothing can be pulled across a shroud or fog edge.
- Sources: fire particles (14 x 20 px, 2 px, 18 px above), vehicles and structures in red health
  (18 x 22 px, 1.5 px; structures larger), behind heat-trail exhausts (9 px, 1.2 px), under the
  Orca jets, and above fresh explosions for their flash light's life (22 x 26 px, 1.4 px fading).
- Budget: 64 a frame. Cost estimate: about 2000 px each, 64 at most: under 0.1 ms; the post-sprite
  copy is a sub-rectangle blit already made whenever a scene effect exists.

### 13.5 Verified / not

By reading: which aircraft lose the discs, the hover on/off rules (same caller and strength), the
dust rules, the shroud-safety test, the draw order. On screen only: every look, whether the jet
sits on the fans, whether the cushion and dust read well, whether shimmer is subtle enough.
Left out: hover water field use; dust by per-wheel position (two alternating side points).


### 13.6 Hover air blast reworked (2026-11-15, after the user saw 13.2 in game)

Report: a flat tan elliptical ring under a Hover MLRS over water beside a cliff; dust-coloured over
water; drawn over the neighbouring cliff rock. Section 13.2 is superseded by this.

- Wrong surface, cause (read from code, not confirmed on screen): unit.cpp passes "water" from the
  land type of the single cell under the hull (`Land_Type() == LAND_WATER`). Shore tiles carry a
  beach / rough land type although most of their art is water, so at a shore or cliff foot the flag
  says land; 13.2 then coloured the whole effect from that one flag. Now the surface is decided in
  shaderfx.cpp `Hover_Cushion` from the cells themselves: the hull centre's cell and eight screen
  sectors 150 leptons out; a cell counts as water when its land type is water or its tile is a
  water or shore tile (`CellClass::Is_Tile_With_Water`). The shader blends per sector, so near a
  shoreline the part over land is dust and the part over water is waves; a water centre is never
  dust. The craft is found by matching the caller's seed ((uintptr_t)this >> 4) against the live
  Units list (compared only); if not found the old shapes are drawn.
- Terrain occlusion: the shape is tested against the world depth at the surface under the hull,
  not at the craft's height: its depth is calibrated from the terrain pass's own depth at that cell
  (`GpuTerrain_Ground_Depth`, read-only), 3 units toward the viewer. Terrain, cliffs or buildings
  standing in front hide it per pixel; sectors whose ground is more than 60 leptons above or below
  the hull's ground get nothing (covers lower ground beyond a ledge, which a depth test alone would
  not). It is in the GROUND list, under every sprite, so it can never cover the craft or another
  unit.
- No ring: fs_cfx.sc kind 16 rewritten. Land: uneven dust clumps (two noise fields, one moving
  outward, one gating bursts in time) thrown from under the skirt, thinning outward with a noisy
  outer limit, all round when hovering, more to the rear and sides when moving; no outline and no
  regular pulse. Water: surface pressed down under the hull, irregular wavelets with foam pushed
  outward, spray flecks at the skirt edge, a V wake aft when moving; white-blue, never dust colour.
  Variation from a hash of the unit's id; the clock is game time.
- Strength: the caller's (lift squared: dies as the craft settles, off at rest) x 0.75 land / 0.80
  water x (0.85 + 0.3 x speed share); land part x by ground: dirt, rough, sand, Tiberium, weeds 1.0;
  rock 0.5; road and railroad: 18% of the dust plus a 0.8 px air shimmer (scene kind 5); snow
  theatre: white powder 0.8; ice 0.4 powder; wet ground x max(0, 1 - 1.6 x wetness). Any pixel is
  capped at 0.85 opacity. Reach 32 px at full lift (2:1), 70% of it settling.
- Cost estimate: one quad per hover craft, about 2 x 32 x 32 px with 4 noise evaluations: well
  under 0.05 ms for 20 craft.

### 13.7 Hover craft blast follows the hull and trails behind (2026-11-16, b36-hover-dust)

Report: the blast still read as a circle; it should come from the craft: air blown down and out from under the skirt, more thrown behind when moving, dust (spray on water, powder on snow) trailing from the back and diffusing, stronger with speed, a little heat haze behind the fans, settling when it stops. Supersedes the shape part of 13.6 (surface rules, depth test, strength rules and the GROUND list stay). Built, not run.

- Hull outline: kind 16 now measures from an ellipse along the craft's facing (half length 0.38, half width 0.25 of the blast radius, `Cushion::HULL_HALF_*`, copied in fs_cfx.sc; the facing is the body facing packed into `P[3]` / 256 as 128ths of a turn). Dust clumps, foam rings and spray are born at that outline and travel along its outward normal, so the cloud is a thickened hull silhouette, not a disc. The blast radius is 40 px (was 32).
- Thrown aft: with speed the reach and density grow on the aft side of the outline (reach 0.16 + 0.14 burst + 0.30 x speed share x aft weight), thin at the front. The old V wake inside the cushion quad is removed; the trail has it.
- Trail (new kind 17, `GPU_CFX_HOVER_TRAIL`, fs_cfx.sc): one oriented quad in the GROUND list from the stern along the direction of travel, ground length 14 px + 66 px x speed share, half width 7 px at the stern widening to 22 px, density falling as (1 - u)^1.4, sideways wander growing with distance, puffs and grain advected aft over wall time. Land: dust in the ground colour; snow theatre: white powder; pavement 18 percent. Water: a churned foam strip, two arms spreading from the stern and spray flecks; white-blue. Four samples along the trail pick water or land per segment (shores blend) and cut the trail where the ground is more than 60 leptons above or below the hull's level. Strength 0.60 land / 0.65 water x lift x speed share (land part x the ground factors of 13.6). The quad's origin is the stern, which is where the shader measures from. A trail with both water and land segments keeps the ground factors on its land segments: the land share travels in `P[4]`, so a road beside a shore still gets 18 percent. Depth test as the cushion's (surface depth under the hull).
- Speed and direction: the speed share is `max(speed / 24, 0.35)` (render tracker speed in leptons per game frame; the Hover MLRS, Speed=7, moves 17 and 25 with HoverBoost 150%) while the caller says the craft is moving and the tracker speed is above 0.5, else 0. It is smoothed per craft on wall time (`HoverState` in `Hover_Cushion`: up 0.25 s, down 0.9 s), so a stopping craft keeps a shrinking trail and the all-round cushion settles instead of switching. The trail direction is the smoothed direction of travel (above 1.5 leptons per frame; else the facing), turning over 0.2 s so it swings behind a turn. State is dropped after 5 s unseen.
- Heat haze: scene kind 5 shimmer 110 leptons aft of the centre and 9 px up (the fans), 1.1 px x lift x (0.45 + 0.55 x speed share), 11 x 8 px; a second one 260 leptons aft that fades in above speed share 0.3 (1.1 px x lift x (share - 0.3)). Pavement gets 1.6 x the haze (it replaces the earlier 0.8 px road shimmer, which showed where dust cannot). Same shroud rule as 13.4. Hover craft add haze only while fewer than 32 of the 64 shimmers a frame are taken, so a crowd of hover craft cannot starve fires and explosions.
- Amphibious wake (14): unchanged API; it now gets the same trail and haze from the same code (water, V arms from the stern, radius 0.8).
- Cost: per craft 2 quads (about 80 x 40 px and at most about 90 x 70 px, roughly 8 noise evaluations each) and up to 2 shimmers; 20 craft in view well under 0.1 ms GPU. CPU: one Units scan (as before), 12 cell samples, one hash map entry. Nothing flashes (slowest noise period under 1 s, no luminance steps), so Reduce flashes needs no branch.
- Look at: a Hover MLRS on dirt, sand, snow, a road, and along a shore; start, run, turn and stop it.

Other ground-hugging effects checked for the same fault, fixed in the same pass: the infantry
blood stain (GROUND list) had no depth test and could paint over a cliff face in front: now tested
at the ground's calibrated depth. Light-vehicle dust (WORLD list) used the uncalibrated depth-line
convention: now the ground's calibrated depth. Barrel smoke, sparks and the other effects are in
the air (not ground-hugging) and keep their tests. CombatFX's own ground dust (combatfx.cpp) is
drawn without depth as it always was (unchanged).

### Aircraft plumes and trails drawn under sprites (2026-11-15)

The Orca jet plumes, the engine heat trails and the engine hot spots of every aircraft that gets them
(Orca family, transport, carryall, Banshee) no longer draw without a depth test. They are still in the
LIGHT list, so they are tested against the world depth target but not graded with the world.

- Jet plume: depth offset is the hub's `Depth()` plus `ShaderFxLook::Jet::DEPTH_BIAS` (3, toward the
  far side), corrected along the quad by the row difference so the effective depth stays equal to the
  hub's along the whole plume. The Orca's body, at the same depth, covers it where they overlap.
- Heat trail and hot spot: placed at the ground depth below the engine (`Ground_Depth_Row`, margin
  `ShaderFxLook::Air::DEPTH_MARGIN` = 1 toward the viewer), so ground vehicles, buildings and the
  aircraft itself in front hide them and the terrain does not. The plume itself is at the aircraft's
  depth, so a tank directly below can still be drawn under the plume.
- Render only; shimmer is unchanged. Built, not run: tune the two constants after a look in game.


### Effects follow the unit's bounce and use wall time (2026-11-15)

- Aircraft effects (Orca jets, engine trails and glows, engine and hub shimmer) are placed at the interpolated coordinate the body is drawn at (`Draw_Position` in shaderfx.cpp, from `RenderInterp::Lerp`) and shifted down by the body's own pixel bob (`Locomotion->Draw_Point().Y`), so they no longer step at tick rate against a smooth body.
- `FlyLocomotionClass::Draw_Point` (render only) bobs on `RenderInterp::Wall_Seconds()` with a 1.33 s period and a per-aircraft phase (`ID & 7`) while the GPU world view is on. The classic view keeps the `Frame % 20` formula. The result stays an integer pixel.
- Hover cushion: its centre uses the interpolated coordinate, and the radius and strength swing by `Cushion::BREATH` (0.08) with the craft's real `HeightAGL` against `HoverHeight` (clamped, so at most plus or minus 8 percent). The simulation bounce (`HoverLocomotionClass::Gravity_AI`) is untouched.
- The cfx effect clock (`Clock()` in shaderfx.cpp, the `Time` field of every shape and the shimmer time) is now `Wall_Seconds()` wrapped at 10000 s, not ticks divided by 15. Event ages (`Frame - p.Frame`, laser age, smoke and stain life) stay in ticks. Still on ticks: the water clock and game seconds in tactical.cpp, and combatfx.cpp:576; they are not cfx shapes.

## 14. Amphibious wake (2026-11-15)

`ShaderFX::Draw_Wakes` (called from `ShaderFX::Render` after `Track_Units`) gives every unit whose type has `SpeedType=Amphibious` or `Float` (stock rules: only the GDI Amphibious APC) a water wake while its hull cell is water or a water tile. It skips units in limbo, sinking, in a transport, on a bridge, above 16 leptons AGL, hidden by cloak, or not visible. It calls `Hover_Cushion` with the water flag set, so the pressure patch, wavelets, foam and V wake are the hover craft's. A hull moving faster than 1.5 leptons per frame (render tracker) gets full strength and the V; a floating hull at rest gets 0.35 strength and a faint ring only. The patch radius is 0.8 of the hover patch (`Wake::RADIUS_SCALE`, new trailing `radius_scale` argument of `Hover_Cushion`, default 1). The sim's Wake animations (`Rule->Wake`, WAKE2 in stock rules) are still created as before, but see 14.1. No shader change, no INI keys. Not run.

### 14.1 Classic wake sprite replaced (b12-wake-dedupe)

On GPU frames `AnimClass::Draw_It` skips an animation of type `Rule->Wake` when `ShaderFX::Replaces_Wake_Anim` says so; the classic view and the simulation are unchanged (the anims are still created by drive, hover and levitate locomotion every 10 frames while moving on water, and by death, sinking and bounce splashes). A unit has a shader wake (`Wake_Kind` in shaderfx.cpp) when it is active, not sinking, in limbo, in transport or on a bridge, not hidden, over water, and is one of: amphibious or floating hull (kind 1, `Draw_Wakes`), hover locomotion craft off the ground and uncloaked (kind 2, the cushion from hoverfx.cpp), or levitate locomotion craft (kind 3, new: `Draw_Wakes` now draws the water wake for it too, so it is not left with neither). Selection is by locomotion and speed type, not by name. A Wake sprite is hidden when such a unit is within 192 leptons (`Wake::ANIM_REACH`, under one cell so a splash beside a neighbouring hull stays) of it in the first GPU frame the sprite exists: `ShaderFX::Render` judges every live Wake animation each frame (`Judge_Wake_Anims`), so a sprite first drawn after scrolling into view is not judged against where its unit has gone since. The verdict is kept per animation (until it has not been seen for 300 frames), so a wake left by a unit that died or left the water stays hidden and fades without popping, while a one-shot splash wake from a unit that is already sinking or dead is drawn because its unit no longer qualifies. Built, not run.

## 15. Dig dirt shader (2026-11-15, reworked 2026-11-16 as b36-burrow-dirt)

The DIG animation (Subterranean APC, Devil's Tongue and any other unit with the tunnel locomotor going down and coming up) is drawn by shader shapes on GPU frames. `TunnelLocomotionClass` calls `ShaderFX::Dig_Event(coord, kind, unit)` next to its three `new AnimClass(Rule->Dig, ...)` lines (kind 0 at turn-done, which starts a dive site, and at descent start, which only marks when the unit began to sink; kind 1 when the unit comes within 50 leptons of the surface, which starts a surfacing site). The hook appends to a 24-entry ring and reads the unit's ID, facing, `MaxSize`, `ROT` and `Rule->TunnelSpeed`; it reads no random numbers, changes no state and leaves the animation, sound and timers as they were. `AnimClass::Draw_It` returns early for `Rule->Dig` when `ShaderFX::Replaces_Dig_Anim()` (GPU cfx recording); the CPU view still draws the SHP.

Scale. Every size is a share of W, the half width in pixels of the unit's footprint: `MaxSize` (the voxel model's largest layer dimension in voxels, about a pixel each at normal zoom) x 0.5, clamped to 16..40 px (24 px when the type has no model). A cell is about 34 px from centre to edge on the ground, so a Subterranean APC throws earth over roughly its own length and a bit more, and a larger digger more.

A site lasts as long as the unit is at it. `Burrow_Watch` (called from `Track_Units` for every subterranean or underground unit, once per game frame) closes a dive site when the unit is underground (`LAYER_UNDERGROUND`) or stops moving, and a surfacing site when the unit stops moving or its locomotor stops reporting `Is_Surfacing` (the levelling-out is over; the second test catches a queued order that starts the next move in the same tick); `Burrow_Sweep` closes the site of a unit that vanished. A site that never closes is closed after 20 s. `Draw_Digs` then draws it from its age in game frames, newest first, at most 8 sites a frame, only where `Visible(site)` is true (inside the map, mapped, not fogged: the terms the old DIG animation was drawn on, so a digger that is visibly diving or surfacing looks the same to every player as before, and no site shows anything a tunnelling unit does underground). `Burrow_Site` is a pure function of the site's age:

- Loose turned earth: a dark ragged stain 1.35 W wide under everything, and a darker open hole (0.78 W) that stays while the unit is in it and fills in 1.2 s (surfacing) or 2.4 s (dive) after the unit is through.
- Crack ring: expands to 1.7 W in 0.75 s.
- Heaps: 5 + W/10 heaps of loose earth round the hole (at about W from the centre, 0.5 to 0.95 W high, 0.36 to 0.56 W half width) that rise as the unit goes down or comes up (time constant 0.9 s for a dive, 0.45 s for a surfacing) and slump to 40 percent of their height once the unit is through (3 s for a dive, 5 s for a surfacing), then fade over 2 s. They are the new shader kind `GPU_CFX_SOIL` (19, fs_cfx.sc), a shaded earth heap with crumbly noise and a ragged top, lit by the world sun (2026-11-16, b53-burrow-clod-light): `Soil_Light` passes the frame's sun or moon direction in view axes (the world light through the isometric basis, the same `GpuSunState` the sprites use, read through `GpuSprite_Get_Sun`) in P[0], P[1], P[3], its day or night level (sun strength over the option strength, 0.35 to 1) in P[4], and multiplies the soil colour by the sun colour. With the sun shading off it uses the voxel light at full level, as the goo does. Heaps behind the hole go on the GROUND list so the unit's body, drawn after it, stands in front of them; heaps in front go on the WORLD list and cover the unit as it sinks.
- Clods: spawn k leaves at k / (14 + 0.5 W) seconds into the dig, while the unit is at it, on its own arc (0.55 to 1.0 s flight, lands 0.8 to 2.6 W from the centre, peaks 0.9 to 2.4 W high), then lies and fades over 0.8 s. At most 64 alive per site, which covers the top rate times the 1.8 s life, so no clod is cut off before it has faded. Each is a shaded lump (`GPU_CFX_SOIL` clod mode), 1.8 to 4.4 px at W 24 (scaled by W), one in five a big lump (1.6 times). A dive throws 60 percent of its clods ahead of the nose (within a 2.4 rad arc), from the nose position while the unit is still pitching in (the nose offset shrinks to zero over the dig-in time `64 / ROT / TunnelSpeed` frames, or until the unit starts to sink); a surfacing throws all round. Strength is high from the start of a surfacing and tapers over about 2 s; a dive builds over 0.5 s and tapers after 2 s.
- Dust: soil-coloured puffs (7 a second, 1.6 s each) roll outward along the ground to 1.5 to 2.4 W while rising a little, and a plume (4.5 a second, 1.5 s each) rises from the hole to 1.7 W, both for as long as the unit is at it. Wet ground (`Render_Surface_State` wetness, rain) holds the dust down: both lose up to 75 percent of their strength (`WET_DUST_CUT`); clods and heaps are unchanged.
- Material: the Dust colour, lightened for dust. Snow ground (snow theatre, clear or rough land) uses the snow colour, with 30 percent of the lumps frozen earth (always the big ones). A Tiberium cell tints the earth 22 percent toward Tiberium green. Colours are read per site, so a dig on road, rock or ice in a snow theatre uses the dust colour.

`Draw_Heave`: the faint disturbance of a unit travelling underground. While a unit is in `LAYER_UNDERGROUND` and moving, `Track_Units` leaves a mark every 3 game frames (2.2 s life): a crack stain 0.8 W wide, a low swell of earth (0.55 W half width, 0.26 W high, alpha 0.34, rising for the first 20 percent of its life and settling) and, on one mark in four, a small puff. A mark is made only under the hidden-objects ground-mark rule (`Underground_Shown`: own or allied units, or another house's unit sensed and deeper than -20 HeightAGL, not `VISUAL_HIDDEN`, cell visible), the same terms as the hidden-objects ground mark and the sensed unit's box and health bar. The original game draws nothing on the ground for an underground unit (its body is behind the ground in the depth test), so the heave never tells a player more than those marks already do. The mark remembers whether the unit is the local player's or an ally's; for any other house's unit the mark is drawn only while that unit still passes `Underground_Shown` (checked each frame, `BurrowTrack::Shown`), so a trail disappears the moment detection is lost and never outlasts the unit.

Cost (frame is CPU-bound): about 95 quads for a site at its busiest (up to 64 clods, 18 dust puffs, 9 heaps, 3 stains), 8 sites at most drawn a frame (about 760 quads worst case, normally one or two sites), plus 3 quads for each live heave mark (11 per underground unit). One `Ground_Depth` lookup per site and per heave mark. `Track_Units` adds one hash lookup and an `Is_Moving` call per subterranean unit per game frame. Nothing is drawn without a GPU recording frame; nothing is saved, synced or fed back into the simulation, and no random number generator is used (`ShaderFX::Hash` of the unit, position and frame). Reduce flashes: the effect has no flash, glow or additive light, so there is nothing to reduce. Constants: `ShaderFxLook::Dig` in shaderfx.h. No INI key. Built, not run; the look is untuned.

## 16. Visceroid slime trails (2026-11-15) and liquid Tiberium goo (2026-11-16, b36-tiberium-goo)

`Track_Units` leaves a ground mark behind every moving small or large visceroid (`UnitTypeClass::IsSmallVisceroid` / `IsLargeVisceroid`) each time it has travelled 36 leptons (distance accumulated in the render-side `UnitTrack`). A mark is made only for a unit on the ground layer, at most 16 leptons AGL, not `VISUAL_HIDDEN`, on a visible cell that is not water; `Draw_Slime` checks visibility again at draw time. Ring pool of 2048 marks, every mark on screen drawn (640 and 480 until 2026-12-03). Constants: `ShaderFxLook::Slime`. Cleared by `ShaderFX::Clear`.

Paced draws (2026-12-03, glow-1272): with the camera zoom on, `Paced_Draw_Due` (mainloop.cpp) lets up to four ticks run undrawn when a frame is slow. `Track_Units` used to drop a unit's track unless it was seen on the tick just before, so zoomed in the trail stopped. A track now bridges up to `Slime::TRACK_GAP_MAX` (8) ticks (`trackgap.h`): speed is per tick, `UnitTrack::Gap` is kept for the wake and aircraft readers, the snow prints count the whole distance, and slime marks are laid every 36 leptons along the whole path since the last drawn frame, each dated to its own tick. Bench key `[Benchmark] DrawEvery=n` (1 to 4) draws one tick in n to reproduce it.

What "Tiberium goop" is taken to mean (the user's words: "For tiberium goop, add liquid goo effects/sheen shaders"): every liquid or slime in the game's art that is Tiberium matter. Four things were found and treated as liquid; crystals (Tiberium overlays, the Crystal ground, the Fiend, the Floater's bladder) were not.

1. The Firestorm swampy and blue mold ground (tile sets 76 to 79, ground classes `GROUND_SWAMP` and `GROUND_MOLD`): the same reading `gpu_ground_shading.md` section 4 reached for the earlier "tiberium goop" request. Section 4 there has the added look (drifting ripple glints, bubbles).
2. The visceroid's body (SHP art, `VISSML` and `VISLRG`).
3. Its slime trail (above).
4. The Chem Spray infantry's green goo: the Chemical warhead's splash animation `CHEMSPLT` now leaves a puddle.

Not changed, and why. Veins and the weed matter round a veinhole already carry a wet sheen and the pulse that another lane restores (`gpu_foliage_veins.md` section 4); nothing here touches them, so the pulse is not doubled. The chemical missile's residue is the `Gas` warhead's `GasCloud` particle systems, which are gas and keep the gas look. There is no puddle overlay or tile in the game data (the only liquid ground is the Firestorm classes above); the Tiberium Waste Facility is a building and its art is unchanged.

### The goo shape (fs_cfx.sc kind 18, `GPU_CFX_GOO`)

One procedural ground shape for the trail marks and the puddles, drawn in the ground list like the old stain (under every sprite, `Ground_Depth` tested, alpha blended). The quad is the blob's box and `p` is in ground axes (x right, y toward the viewer), so the blob is round on the ground and flattened by the isometric squash like the old stain. `p0` radius px, `p1` wetness (1 fresh, 0 dried), `p2` to `p4` the direction to the sun. Output is premultiplied: the body, plus the sheen and bubbles added on top.

- Thick slow ripple: a height field (a dome that thins to the rim plus two layers of value noise drifting at about 0.1 to 0.16 noise units a second) gives a normal by finite differences.
- Sheen: Blinn specular of that normal against the sun and a view vector fixed to the isometric camera (ground axes (0, 0.866, 0.5), the 2:1 dimetric view), exponent 24 when nearly dry to 90 when wet, strength 0.60 of warm white; a broad low term (exponent 6) and a Fresnel sky tint (cool blue-white); a glisten band (a sharpened slow sine along the ground) that slides over the blob and modulates the highlight between 0.45 and 1. All of it is times wetness, so the glisten fades as the mark dries. The dome tilts at the rim, so the sun-facing meniscus catches a bright edge.
- Rim: the noisy outline is faded out between 0.84 and 1 of the quad's radius so it never ends on the quad's straight edge; opacity runs from 0.28 at the rim to 1 in the thick middle, and the thin rim is a lighter yellow-green (light through a thin film) instead of the body colour.
- Glow: a faint inner Tiberium-green pulse in the body (period about 9 s, per-mark phase), and for fresh marks a separate additive `GPU_CFX_GLOW` quad on the LIGHT list (after the lights, so it shows at night: strength 0.12 at full night, 35 percent of that by day, over the first half of a mark's life; `ShaderFxLook::Goo`).
- Bubbles: the blob is cut into cells of 5.5 px (up to 13 px for a large puddle); each cell shows a bubble in 38 percent of its cycles (cycle 3.5 to 8 s; position, size and presence from hashes of the cell and the cycle number; the centre stays within 0.45 to 0.55 of the cell and the radius at most 0.25 of it, so the popped ring never reaches the cell's edge). It fades in over the first 8 percent of the cycle, swells over 80 percent of it, pops as a bright ring that spreads to 1.25 times its size and fades within 15 percent of the cycle, with a sun-side highlight dot while it swells. Only on thick goo and while wet enough (the bubbles stop as the mark dries). Under the accessibility option Reduce flashes the pop flash is 40 percent weaker (the shape reads it from the quad's age slot, the visceroid body from its third tag parameter, the terrain from the grass blade's existing calm flag `u_grass[0].w`); nothing else here flashes.

The sun is the engine's voxel light (`VoxelLightSource`) converted to ground axes by the same formula `Gpu_Sun_State` in tactical.cpp uses (`Goo_Sun_Update`, once a frame; view-up from `VoxelTc::View_Up`), so the highlight sits on the same side as the painted art and the unit shadows. When the voxel light is unset the fixed direction (-0.45, -0.50, 0.74) (up-left, high) is used, and its height is kept at 0.25 or more so a low sun never removes the sheen. It does not depend on the sun shading option.

### Slime trails

`Draw_Slime` draws one goo blob per mark (`BODY_A` 0.50 fading to nothing over 16 s, large visceroid 1.35 times wider) instead of the stain plus a flat highlight stain. Wetness is `1 - life / GLOSS_DRY` with `GLOSS_DRY` 0.45, so the glisten, the bubbles and the glow last the first 45 percent (the glow the first half) and the dark smear then fades out dry. The old flat highlight stain and its `GLOSS_A/R/G/B` constants are gone.

### Chem Spray puddles

`Track_Puddles` (once a frame) finds each live `AnimClass` of type `CHEMSPLT` (the Chemical warhead's `AnimList`) and, the first time it sees that animation at that spot, adds a puddle (ring of 48, `ShaderFxLook::Goo`). It spreads from 45 to 100 percent of 24 px (a fifth either way, by a hash of the place) over 0.9 s with a quick fade-in, stays wet for 60 percent of its 22 s life and fades over the last quarter. Nothing is made on water, on a cell the player cannot see, or for a splash more than 208 leptons (two height levels) above the ground under it (on a bridge or in the air). A splash within 96 leptons of a live puddle wets that puddle again (its age goes back to the end of the spread) instead of stacking a new one, so a trooper firing at one target keeps one puddle wet. The animation is only read; matching is by address and its place (X and Y; the puddle itself sits on the ground under it) and ends once the animation has been gone more than 6 game frames. The animation type is found by its INI name `CHEMSPLT`, the one name this lane depends on (`RULES.INI` gives the Chemical warhead's `AnimList` that name).

### Visceroid body (fs_gpusprite.sc effect kind 9, `GPU_FX_GOO`)

`UnitClass::Draw_It` tags the visceroid's SHP draw with `SpriteFx_Tag_Visceroid` (phase from a hash of the unit id, size class small or large). `Fx_Goo_Colour` changes colour and rim alpha only; the image and its depth never move, and the art stays the base. Sheen: the specular of the pixel's normal against `u_spriteSun[0].xyz` (the baked normal from the SHP unit page when it is bound, else a dome fitted to the image) with exponent 40 and the same sliding glisten band, a small Fresnel sky sheen, and a slow thick ripple in the brightness (about 5 percent either way). Glow: Tiberium green at 0.05 to 0.09 of the pixel's lit brightness (more on the greener pixels), 2.6 times that at night. Bubbles: 9 px cells, 28 percent of cycles (4 to 9 s). Rim translucency: up to 20 percent of opacity on pixels whose normal faces away from the viewer. The effect skips the visceroid's shadow draw. A tagged visceroid no longer takes the vehicle rain and snow film (`u_spriteWx`), which shares the record's tag slot; goo does not hold snow. The tagged sprite still takes the sun shading and the object light as before (the kind was added to the sun shading's gate). `Visceroid_Lights` adds a faint green world light under each visceroid at night (up to 8, reach 1.6 cells, 0.12 at full night, a slow swell), as `Floater_Lights` does for the Floater.

### Cost

CPU: the slime pass writes one goo quad per mark instead of two stain quads, plus one glow quad for marks in the first half of their life (at most about 480 + 240 quads a frame); `Track_Puddles` walks the animation list once a frame with one name comparison per active animation (a few hundred at most); `Visceroid_Lights` walks the unit list once a frame at night, as `Floater_Lights` does. GPU: the goo shader costs about 12 noise samples (three height evaluations of two noises each, plus the edge noise) and one bubble cell per pixel, over quads of about 15 by 8 px (puddles 48 by 24 px); the sprite effect runs on visceroid pixels only. The quad total stays inside `GPU_CFX_MAX_QUADS`. No new draw calls, textures or uniforms. Built, not run; the look is untuned.

## 17. EM Pulse cannon: ball, burst and stunned arcs (2026-11-15, reworked 2026-12-26)

GPU world view only, render-only; `fs_cfx.sc` kind 39 (`GPU_CFX_EMP_DOME`), `code/empfxmath.h`, no INI key. Constants: `ShaderFxLook::Emp` (shaderfx.h).

- Ball in flight: the `PulsPr` projectile (`EMPulseWeapon` and `MobileEMPulseWeapon`, image `PULSBALL`, sprite replaced) draws a violet-cobalt plasma halo, an inner white-cyan core, a longer ionised trail, forked crawling arcs, a moving ground glow, and a `FLASH` light riding with it. `ShaderFX::Draws_Bullet` returns true for it so `combatfx.cpp`'s generic orange tracer is skipped. Positions come from `_Bullets`; nothing is drawn where `Visible` is false.
- Burst (`Draw_Emp_Pulses`, `Draw_Emp_Ball_Burst`): reads each live `EMPulseClass` (`Center_Cell`, `Radius_Cells`, `Frames_Alive`) and expands a 32-slice two-band 3D electrical plasma hemisphere (`GPU_CFX_EMP_DOME`, 48 non-degenerate quads in `GPU_CFX_LIGHT`) over 38 frames (`EmpFxMath::DOME_FRAMES`), reaching 100 % of `Radius_Cells() * CELL_LEPTON * LEPTONS_TO_PX` (11 cells for the cannon, 6 for the mobile EMP, 2 for the limpet proximity mine) by `u = 0.63` while holding high intensity (`>= 0.85` envelope) at arrival. Vertex screen positions keep a smooth non-folding 3D spherical profile across cliff drops while lifting depth over uphill terrain (`Ground_Depth_Row`) and fading softly against foreground occluders in `fs_cfx.sc`. Inside the dome, domain-warped 3D sphere-projected ridged noise draws white-cyan electrical filaments over a translucent cobalt-violet shell alongside a secondary inner surge wave, an initial central plasma orb with horizontal `GPU_CFX_GLINT` spikes, crooked 5-segment forked 3D lightning tendrils arching from the core to `0.96..1.00` of the outer rim, tangential rim-crawling arcs, a `GpuPost_Fx_Scene_Ring` refractive front (when `Ring_Seen` holds), and 14 frames of residual ground ionization arcs. `Emp_Lights` expands the central `FLASH` light to `Radius_Cells() + 1.5` cells and carries six wavefront lights out to the perimeter. Non-EMP warheads that reuse `PULSEFX1` or `PULSEFX2` (Firestorm's `Stinger`) draw a compact 64 px electrical ball burst without refraction. Under `ReduceFlashes=Reduced`, flash strength and dome peak scale down and arc re-stepping slows to 40 %. A loaded save past frame 52 of a pulse shows no burst.
- Stunned objects: `Draw_Emp_Stunned` draws crackling arcs over every unit, infantry and structure with `StunDuration > 0` that stands inside a live pulse (radius plus one cell), for as long as the stun lasts; up to 192 objects a frame, nothing for hidden or unseen ones. `StunDuration` is only read.

## 18. Footprints and track marks in snow (2026-11-15)

Before this section nothing of the kind existed: the only snow-related ground effect was the paler, fainter spray of 13.3 for vehicles on snow-theatre ground, which only appears at speed and is gone in under a second. The user could not tell footprints and tracks from it because there were none.

- Where: snow theatre only (`Scen->Theater == THEATER_SNOW`) on cells whose land type is clear or rough. Roads, rails, rock, ice, water, beach, Tiberium and bridges get nothing. Other theatres get nothing: `Render_Surface_State` reports snow only on snow maps and the weather system has no snow lying on ground there (gpu_weather_surfaces.md, "Not done").
- Who: infantry leave paired footprints, one foot per 56 leptons walked, 14 leptons either side of the path (2.6 x 1.5 px). Tracked and wheeled vehicles leave a band under each of their own tread or wheel strips; gauge, width and dab spacing come from the vehicle's model (section 27). Legged vehicles (SpeedType Foot) leave one large footfall (7 x 4 px) per 150 leptons, alternating sides. Hover, hovering resting units, amphibious and floating hulls, aircraft and anything above 16 leptons leave none. Hidden or cloaked objects, units on cells the player cannot see, and marks outside the visible map are skipped.
- Look: `GPU_CFX_STAIN` dabs in the ground list (under every sprite), alpha blended, pressed-in blue-grey (0.46, 0.55, 0.74), depth-tested against the terrain through `Ground_Depth` like the slime trail. Strength 0.34 to 0.6, fade-in 0.15 s.
- Time: `Draw_Prints` advances a snow clock from the wall clock (so pausing does not freeze it); a mark lives 60 clock seconds and the clock runs at 1 + 2 x snowfall, so marks last about 20 s in full snowfall. Ring of 2400 marks, 1800 drawn per frame (`ShaderFxLook::Prints`).
- Code: `Vehicle_Prints` (called from `Track_Units` per vehicle), `Track_Feet` (end of `Track_Units`), `Add_Print`, `Snow_Ground`, `Draw_Prints` in shaderfx.cpp. Render only; no sim state, no random numbers, nothing saved.
- Tunnels (b30-tunnels): a vehicle or soldier riding a map tunnel (`CurrentTube >= 0`) leaves no prints, dust or slime, because its position runs under the hill and the marks would have been laid on the higher ground above. `Track_Units` treats its speed as zero and `Track_Feet` skips it; marks resume at the exit mouth. The same rider casts no light-cast shadow, headlight pool or hover cushion (gpu_hidden_objects.md 3.1).
- Limits: bands are chains of overlapping dabs, so they look slightly beaded at low zoom. Built, not run. Until section 27 the gauge was a function of hull strength.

## 19. Meteor storms (2026-11-15, b18-meteor-shading)

GPU world view only, render-only; no new shader kind, no INI key, no option. Constants: `ShaderFxLook::Meteor` (shaderfx.h). Code: the "Meteor storms" block in shaderfx.cpp (`Track_Meteors`, `Gather_Meteors`, `Draw_Meteors`, `Draw_Meteor_Impacts`, `Meteor_Lights`), called from `ShaderFX::Render`, `Add_Lights` and cleared by `ShaderFX::Clear`.

What a meteor is here: any `AnimClass` with `IsBouncing` and `IsMeteor` (METLARGE and METSMALL, made by the Meteor Shower trigger action) and any `VoxelAnimClass` with `IsMeteor` (METEOR01 and METEOR02, made by the Meteor Impact action). Both fall on `BounceClass`: constant velocity, with gravity taken before the move and given back after, so the real path per frame is `Velocity` minus `Gravity` in Z. The sprite or voxel art is untouched; the effect is drawn over it.

- Once per game frame `Track_Meteors` copies position, per-frame travel and a predicted landing point (four height lookups) into a render-side table keyed by the object. Nothing is written back and no random number is drawn; variation comes from `ShaderFX::Hash` of the meteor id.
- Body: a white-hot glow core, a wide red halo, and a flame made of two jet shapes (red-orange long, yellow-white half as long) laid along the true path projected to the screen, so the flame follows the fall direction and its length follows the speed (7 frames of travel, 40 to 240 px). Five embers cycle behind the body, thrown sideways and dropping, and four dark smoke puffs sit along the path, spreading and climbing as they age.
- Before landing: for the last 45 frames a dark patch (stain, ground list) and a hot orange glow grow at the landing point, and a light of the same colour grows there (up to 5 cells reach); a second light rides on the body (3.2 cells). Small meteors (METSMALL, METEOR01) scale every size and reach by 0.7.
- Position: the body effects sit on the tick position, not a smoothed one, because `RenderInterp` does not smooth anims or voxel anims and the art steps once a tick; a smoothed core and flame lagged the art by up to a frame (about 20 px for a voxel meteor) and shook against it. The time to landing still counts down smoothly (`Remaining - alpha`), so the ground patch and light grow without steps.
- Landing: the table entry disappearing is the landing. A meteor last seen `gap` frames ago counts when `gap` is at most its remaining fall plus 3 frames, so frames that pass without a render (unfocused window in a network game) do not lose landings; the event is dated to the predicted landing frame. If it vanished with 12 frames or less of fall left, `Meteor_Landed` stores an event (ring of 32): at the predicted ground point, or one frame further along the path when it ended early on a structure. The event draws a 9 frame flash with an 8 cell light, two shock rings over 30 frames (5.5 cells), six dust puffs for 56 frames, an orange afterglow of 110 frames (light of 3 cells for 90 frames) and a dark scorch fading over 400 frames. Tiberium meteors (IsTiberium) tint the rings, dust and afterglow green. A landing in water gets pale rings and the flash only; the sim's own splash anim stays.
- Cost and caps per frame: a full meteor is 15 quads (2 jets, 2 glows, 5 embers, 4 puffs, 2 ground shapes) and 2 lights; at most 24 are drawn in full, nearest to landing first, and 24 more in lite form (glow, one short jet, ground spot: 4 quads, no light). At most 20 meteors carry lights (40 lights). Landings draw at most 24 events of about 12 quads each, 10 afterglow lights. Worst case about 700 quads, 82 lights, well inside the 12000 quad and 2048 light limits. Meteors off screen or on cells the player cannot see (`Visible`) cost only the table update.
- GpuWorld off: nothing here runs (`GpuCfx_Recording` is false), the table is never filled, the classic draw is unchanged.
- Limits: the size and tint of a meteor come from the type name and `IsTiberium` (the small meteor carries the Tiberium), not from a new rules key. A landing on a bridge or a structure is placed by the last path point and not exactly. The flame is drawn over the voxel without per-voxel emissive shading of the body itself. Built, not run; the look is untuned.

## Dropship engines, vapour trail and landing dust (2026-11-16, b30-dropship-fx)

GPU world view only, render-only; no new shader kind, no INI key, no option (on by default). Constants: `ShaderFxLook::Dropship` (shaderfx.h). Code: the "Dropships" block in shaderfx.cpp (`Track_Dropships`, `Draw_Dropships`, `Draw_Drop_Vapour`, `Draw_Drop_Blasts`, `Dropship_Lights`), called from `ShaderFX::Render` and `Add_Lights`, cleared by `ShaderFX::Clear`.

Which ships: every active aircraft whose type has `IsDropship=yes` (`DSHP`: the Orbital Drop wave ships, see dropship_mode.md, and the campaign reinforcement dropship). They had no engine effect before (`Air_Style` and `Is_Orca_Fan` both return nothing for them); only the stock DROPLAND anim (PODRING) plays under them at height 300. It is left as it was.

- Tracker: once per game frame (a gap of up to 4 skipped frames is tolerated) a render-side table keeps each ship's ground speed, climb rate, height and a spooling engine thrust 0..1: 0.55 hovering, +0.20 at full speed (30 leptons a frame), +0.30 climbing (16 a frame, the rate fly.cpp climbs at), +0.20 braking down (48 a frame). Thrust rises 0.20 a frame and winds down 0.04 a frame, so the engines fade for about a second after touchdown. It also notes touchdown (height reaches 0) and lift-off (height leaves 0).
- Engines: two lift nozzles 150 leptons either side of the centre and 60 behind it. Each gets the Orca jet shape (kind 15, LIGHT list, same depth rule as `Jet`), 5.5 px half width, length 16 px hovering plus 10 at speed, 16 climbing, 12 braking, times a thrust factor; shortened near the ground. Heat shimmer (scene kind 5) sits under each nozzle and, once the ship moves, a second one 160 leptons behind it.
- Vapour trail: each nozzle leaves a puff every second game frame while thrust is at least 0.25, placed at the nozzle's own world position, so the trail is the path actually flown (descent, hover, ascent, the line in). A puff lives 3.4 s: hot orange with a glow for the first 22 percent, then grey-blue vapour that widens from 6 to 26 px. The jets first carry each puff down up to 720 leptons, most of it in the first 5 game frames (30 percent of that at full speed), and stop it 24 leptons above the ground it was left over: faster than the 48-leptons-a-frame landing descent, so the vapour of a ship coming down stays below its hull instead of hanging over it (review fix), and near the ground it spreads out at ground level. It then rises about 70 leptons slowing, spreads up to 110 leptons sideways and drifts with the director's wind; stronger and larger with thrust. WORLD-list puffs (kind 6) plus a small LIGHT-list glow on the hot ones. Pool 640, at most 480 puffs and 96 glows drawn, newest first.
- Landing dust: the hover craft's dust shape (kind 16, GROUND list, depth-tested at the ground under the ship, per-sector water and level bits as in 13.6) at a radius of 34 px growing to 86 px (about 2.5 cells) as the ship comes down: strength (1 - height / 1500 leptons) ^ 1.4, full at touchdown, then dying away as the square of the remaining time over 3.5 s. At lift-off the same strength returns and falls as the ship climbs. Surface by cell: dust on clear, rough, beach, Tiberium and weeds; snow powder on snow theatre ground and ice (0.85 and 0.45); pavement 0.35; rock 0.5; wet ground cut as for the hover craft; water or a shore tile gets the water look (pressed surface, foam, spray).
- Touchdown and lift-off bursts (12 events remembered): a ring of 18 puffs thrown along the ground from under the ship, the front reaching 640 leptons (about 85 px) with a fast start that slows (1 - exp(-2.4 s)), each at its own height above the terrain and dropped where the ground is more than 80 leptons off the ship's level or not seen; five billows that rise 230 leptons and spread. 3.4 s at touchdown, 2.6 s at lift-off (85 percent size). Each puff takes its surface from its own cell: dust, white powder, spray (kind 12) on water, small and pale on pavement. On water two expanding pressure rings (kind 14) run out as well.
- Light: a FLASH light on the ground under each nozzle, warm (1.0, 0.74, 0.44), 0.32 times thrust, reach 2.6 cells, scaled by how near the ground the ship is (nothing above 1800 leptons) and by darkness: 0.10 by day rising to full as `Scen->CurrentAmbientLight` falls 0.5 below daylight. Visible cells only, hidden ships none.
- Cost and bounds: full treatment (shimmers, lights) for the first 6 ships on screen a frame; further ones still get plumes and the ground blast. Per ship: 2 jets, up to 6 shimmers of the shared 64 (drawn before the fire and blast shimmers, so 6 detailed ships could take 36 of them), one dust quad, 2 lights. Trail and bursts are pooled (640 puffs; 12 events of about 25 quads), drawn only when on or near the screen and seen. Ships more than 420 px off the view leave no new puffs or bursts. Worst case, 16 ships landing together: about 480 trail quads plus 300 burst quads plus 16 dust quads (up to about 40 000 px each with 4 noise evaluations) and 12 lights (lights are capped at 6 ships): well under the 12000 quad limit, estimated under 0.3 ms GPU. Not measured.
- Limits: nozzle positions and sizes are estimates (the DSHP voxel was not measured, see the constants); the ship has no bob; the fan blur is not involved. Not seen in game; built, not run. With the GPU world view off nothing here runs (`GpuCfx_Recording` false, the tracker never fills).

**Toned down (2026-11-20, FX13).** The user: "Dropship looks like it's on fire too much lol". The orange jets, the trail's orange glowing puffs and the warm ground light read as a burning craft. The 2026-11-19 fire shaders (commit 4be8df4e) do not touch the dropship: `DSHP` has no fire animation, and its damage marks and `DamageParticleSystems=` sparks appear only once it is hit. Now: the jets are pale blue (0.70, 0.85, 1.0), alpha 0.45, half width 4.5 px, length 11 px hovering plus 6 at speed, 10 climbing, 8 braking. The trail leaves a puff every third game frame, lives 1.8 s, widens from 5 to 16 px at alpha 0.16, glows pale blue (0.78, 0.88, 1.0) at 0.22 for its first 8 percent only, and has no warm under-glow (puff `P[3]` 0). The ground light is pale blue (0.78, 0.86, 1.0) at 0.24. The landing dust, the touchdown and lift-off bursts and the shimmer are unchanged. Built, not run.


## 20. Explosion shading (2026-11-16, b30-explosion-shading)

GPU world view only, render-only, on by default; no INI key and no option row (Reduce flashes on the Accessibility page covers it). The classic view and the simulation are unchanged. Constants: `ShaderFxLook::Blast` (shaderfx.h). Code: the "Explosions" block in shaderfx.cpp (`Track_Fireballs`, `Draw_Fireballs`, `Fire_Lights`, `Draw_Debris`), `ShaderFX::Tag_Explosion_Anim`, `Blast_Note`, `Blast_Warmth`; sprite kind `GPU_FX_EXPLOSION` (8) in fs_gpusprite.sc; scene kind 6 (shock ring) in fs_worldfx_scene.sc with `GpuPost_Fx_Scene_Ring`. Built, not run.

### 20.1 What was active before this section (answer to "explosion shaders active yet?")

By default in the deployed build, on every frame where the GPU draws the world (`SUN.INI [Video] GpuWorld=yes`, set; Modern HD visual mode, which is the default of `bgfxbackend.cpp` `_VisualMode`; not a compare frame; `GpuCfx_Recording()` true) and only for what the player can see (`Visible()`: mapped, in the local radar, not fogged):

- the dynamic explosion light, as a FLASH light of the light pass (Bright warheads only: `Combat_Lighting`), which feeds the simulated HDR; bloom only appears where flashes pile past `HDR_HOT`, so a single blast does not bloom (gpu_lighting.md section 10);
- CombatFX's sparks, embers, dust, smoke columns and flash glows, drawn by the shader kinds (smoke noise-shaded, glows hot-cored, sparks as streaks), section 6;
- the hit flash and cooling hot spot on a struck vehicle, aircraft or structure (section 6);
- a faint heat shimmer above a fresh explosion for the life of its flash light (section 13.4, `Draw_Blast_Shimmer`);
- meteors, the ion cannon and EMP pulses have their own effects (sections 4, 17, 19).

Not active before: the fireball sprite was the original animation drawn unchanged, there was no shock ring, no ground glow, no extra light for explosions without a Bright warhead, no debris and no warm underside on smoke; effects_overhaul.md still listed bloom and shockwave distortion as proposals. Evidence for "running": all eight logs from 2026-11-15 22:06 to 2026-11-16 01:01 print `GpuWorld=1/1`; 112 of the logs in `Debug` carry a `BENCH combatfx=... fxlive=<n>` line with live particles, the last at 00:24 (the most recent sessions are menu length and show `fxlive=0`). No log line reports the shader layer itself, so "drawn correctly" has never been checked on screen.

### 20.2 What each explosion gets now

An explosion fireball is any `AnimClass` of a type that a non-EMP warhead lists in `AnimList` and no EMP warhead lists (Firestorm's `Stinger` also lists the EMP art PULSEFX1 and PULSEFX2, which keep their own pulse effect), not in `SplashList`, not named PIFF*, and at least `MIN_PX` (36) wide in its art canvas (read from the shape set). Each is remembered once per game frame (`Track_Fireballs`, a read of `Anims`; a ring of 64) and every effect is a pure function of its age. K = art width x multiplier / 100. Art widths from the SHP headers: EXPLOSML 28, XGRYSML1 19, XGRYSML2 36, XGRYMED1 39, S_CLSN22 44, XGRYMED2 51, EXPLOMED 61, S_CLSN30 62, TWLT050 66, EXPLOLRG 77, S_CLSN42 87, TWLT070 92, S_CLSN58 124, TWLT100 132; PIFFPIFF is excluded by name. The multiplier is 1 for a projectile impact; 1.25 for a destroyed vehicle (a mark left by `Object_Hit`); 1.35 plus 0.08 per extra footprint cell (to 1.7) for a destroyed structure; 1.25 for a blast of its own (`Combat_Lighting` with `forced` false: crashes, collateral and scripted explosions, via `Blast_Note`); 1.4 when that blast is the C4 warhead (demolition charges); 1.2 for the ion storm warhead. Where several marks match one fireball the largest counts, so the collateral blast of an exploding structure does not shrink its kill. Bullet hits (PIFF, the smallest XGRY and EXPLO art) are below the width floor and get nothing.

1. Fireball: the sprite's colours are lifted by the shader (kind 8, colour only, applied to translucent frames too). Flame pixels (red well above blue) rise with their own brightness, the brightest pixels go toward white-yellow while the ball burns, and later the dim flame edges cool toward smoke grey-brown, all from the art's own pixels; strength 0.35 to 1 by K. Round it, from K 0.36: a halo and a hot core glow (glow kind, LIGHT list, ungraded, depth tested) that rise in 10 percent of the life, hold to 30 percent and cool, colour from (1, 0.82, 0.45) to (1, 0.30, 0.10). Bloom: the post pass has none of its own; its HDR bloom takes the FLASH lights, so the extra light below feeds it where flashes overlap.
2. Shock (K 0.60 and up, one per place and moment): a ring expanding to `24 + 1.25 x (K x 100)` px (cap 220) over `12 + 12 K` frames. Two parts: a bending ring (new scene kind 6: the picture behind the band is pushed outward ahead of the front and pulled back behind it by at most `2 + 2.2 K` px, cap 4, thinning as it grows; depth tested along the ground's rows; drawn only when the ring's whole reach is seen, so nothing bends across a shroud or fog edge) and a thin dust ring on the ground (soil colour of the theatre, white on snow, alpha 0.24 fading; none over water). The existing CombatFX ring (24 or 40 px, tier 2 and 3) stays; this one is wider and slower.
3. Light: the simulation's explosion light (Bright warheads) is untouched. Where none is within 1.5 cells, a K 0.55 and up fireball adds a FLASH light (warm, strength `0.30 + 0.22 K`, reach `2 + 2.5 K` cells, `7 + 6 K` frames, squared fade, at most 12 a frame). CombatFX smoke puffs within two fireball radii of a burning fireball take the warm underside (`Blast_Warmth`, up to 0.9) while it lives; the flash lights lift the smoke like the ground under it.
4. Ground (K 0.74 and up, not over water): a flattened ellipse glow of 1.6 fireball radii, 42 frames, cooling orange to deep red, alpha 0.34 squared down. No stain: the sim's scorch and crater smudges are the only marks.
5. Debris: a destroyed vehicle throws 7 and a destroyed structure 8 plus 2 per extra footprint cell (to 18) glowing streaks on ballistic arcs (speed 9 leptons a frame, 26 up, gravity 1, life 26 frames, 2.2 frames of tail, orange cooling to red, half width 0.9 px; LIGHT list tracer kind). A blast of its own at K 0.74 and up throws 6 (aircraft crashes, charges) unless a kill already threw within 8 frames and 560 leptons. CombatFX's short sparks stay as they were; the debris is slower, longer and larger. The sim's `DebrisTypes` voxel debris is untouched.
6. Meteors: a fireball within 6 frames and 512 leptons of a landing in the meteor table (`_Impacts`) is the meteor's own explosion animation (TWLT070 and TWLT100 are also ordinary HE and napalm art); it is marked `Meteor` and given nothing, so the meteor effect is not doubled. Ion cannon blasts list no warhead animation and are not seen here.

Also: a K 0.60 and up fireball adds a heat shimmer over itself for its life (the shared 64 shimmer budget), unless the simulation's explosion light is within 1.5 cells: `Draw_Blast_Shimmer` already shimmers over that one.

Air bursts: a fireball 2 levels or more above the ground under it (`2 x LEVEL_LEPTON_H`, the test `BulletClass::Detonate` uses for a hit on an aircraft) gets no shock ring and no ground glow; its glow, light and sprite lift stay.

### 20.3 Reduce flashes

`AccessOptions.ReduceFlashes == Reduced` (accessoptions.h) now also halves, in the GPU world view: the simulation's explosion flash light (`tactical.cpp`, `DLIGHT_EXPLOSION` peak), the extra explosion light, the fireball halo and core, the ground glow, the debris streaks, the sprite lift, and the meteor landing flash (ground flash glow, upper glow, flash light), through `Flash_Scale` (0.5, `Blast::REDUCED_FLASH`). Timing and shapes are not changed. The ion cannon strike and EMP flashes are still full, and so are two small pre-existing ones: CombatFX's three-frame warm glow at a non-Bright impact (`CombatFX::Impact`, radius at most 21) and the hit flash on a struck object (`Draw_Hits`). The `DLIGHT_EXPLOSION` halving sits in the shared glow gather, so with Reduced set it also dims the Modern HD transient glow when the GPU world view is off; with the default (Full) nothing changes there.

### 20.4 Cost for a barrage of fifty explosions (estimate, not measured)

CPU: one pass over `Anims` per game frame (a pointer test, a type cache lookup and a hash lookup per anim); at most 48 fireballs drawn; the mark, event and throw tables hold 32, 64 and 24 entries. Shapes per frame: at most 48 x 2 glow quads (about 20 000 px for a 77 px ball, so about 1 M px for fifty), 10 rings x 2 quads (dust ring up to 500 x 250 px, bending ring up to 450 x 225 px: about 2 M px worst case), 6 debris throws of at most 18 streaks (shared 240 tracer cap), 12 lights (of the 2048 light limit). The scene pass copies the bounding box of every scene quad once (up to the whole view: about 33 MB at 4K) whenever any ring or shimmer exists; that copy already existed for heat shimmer. Fifty simultaneous blasts therefore cost about 0.1 to 0.3 ms of GPU time on the user's card [E]; the sprite colour change is a few extra ALU operations per fireball pixel.

### 20.5 Limits

- Not run. Every size, colour and strength is a guess against the art widths above; the first look in game is the test. The K thresholds are the main dials.
- The glows are drawn after the weather and the grade, so at night and in storms they are ungraded (emissive) while the sprite beneath is graded like any other sprite; the fireball sprite itself is not removed from the grade.
- Debris and the extra scale depend on marks the simulation's calls leave: a kill that does not pass through `Explosion_Damage` (for example a scripted `Take_Damage`) still gets its fireball effects by size, but no kill debris unless its blast is an own blast of K 0.74 or more.
- A building destroyed with several fireballs shares one ring, one light and one ground glow (the first to appear); the others get their own glow and sprite lift only.
- The bending ring assumes the 2:1 ground ellipse; it is skipped when any part of its reach is not seen, so next to a shroud edge a big blast has only its dust ring.
- Art whose shape set is not loaded yet is ignored for that frame.

### 20.6 The shock as a standing front (2026-12-12, shock-2704)

The owner: the shockwave "is too 2D when it's used for explosions and just feels simulated". The ring of item 2 above
was one flat ellipse on the plane through the blast's own ground height: over lower ground it hung in the air, over
higher ground the depth test cut it in straight lines, and it had no height. `Draw_Fire_Ring` (shaderfx.cpp) now draws
the front in `Blast::FRONT_PIECES` (36) pieces; the reach, timing and K thresholds are unchanged.

- Each piece end is the world point at that angle round the blast (a world circle is the 2:1 screen ellipse; screen angle
  = world angle + 45 degrees, `Front_Point`), at its own `Get_Height_GL`, projected on its own, with the ground depth of
  its own point, so the front climbs slopes, drops down terraces and is hidden by cliffs and structures in front of it.
- A low wall of dust stands on each piece (fs_cfx.sc kind 30 `GPU_CFX_SHOCK_FRONT`, WORLD list, alpha, drawn with
  `GpuCfx_Quad`): near side `9 + 14 K` px tall, far side 55 % of that, shrinking with `(1 - v)^0.6`, strength 0.80 x the
  old ring's fade; billows rise through it and tear its top. The depth keeps the base row's value up the wall (as
  `GpuCfx_Upright`).
- The air bends inside the same wall (scene kind 8, `GpuPost_Fx_Scene_Bend_Quad`): pushed outward along the screen radius
  by the old `BEND_PX_*` amount, most a third of the way up; tested per pixel with the base row's depth key; drawn only
  when the whole reach is seen (`Ring_Seen`). The cliff collapse keeps scene kind 6 and `GpuPost_Fx_Scene_Ring`.
- Dust rises where the front has passed: 10 puffs, each kicked at its own moment and rising 14 px over 0.8 of the
  front's life. `Ground_Dust_Share`: soil 1, roads, rock, ice, walls, rail and tunnels 0.35, water none (the wall is not
  drawn over water; the bend is).
- Units and infantry on the ground within 96 leptons of the front get a dust puff at their foot, pushed outward (at most
  24 a frame).
- Hidden `[Debug] ShockFront=<percent>` (0..300, default 100) scales height (to 2x), dust and bend, for captures only.
- Ion storm strikes (`FIRE_STORM`, marked by `Blast_Note`) keep the 26.12.13 flat dust ring and scene kind 6 bending ring
  (`Draw_Storm_Ring`, constants `Blast::STORM_*`): the ion storm's look was out of scope (fix round of the review).

Left out: a light push on objects the front passes (the explosion's own light already reaches them), puffs at the feet of
structures, a spray ring over water. Captures (cliffsin, 3840x2160 zoom 1, base 26.12.13 against this build, built value
and 50/200 %): `docs/_triage/shots-fixes-2700/shock-2704/owner_sheet.png`. Cost: in a moment with about 36 fronts at once
(twelve TWLT100/EXPLOLRG/TWLT070 blasts every 10 frames), two base/new pairs on a machine where other bench games were
running gave median frame times 8.1/9.5 ms (base) against 10.7/10.8 ms (new) and GPU 5.9/8.2 ms against 8.8/9.3 ms:
about 1 to 2.5 ms more per frame at that load, within a noisy measurement.

Round 2 (2026-12-12, the owner's answer "200. I'd honestly apply this to the ion cannon too"):
- The built strength is what `ShockFront=200` drew: wall `18 + 28 K` px, strength 1.60 (alpha capped at 1), the front's
  own bend `Blast::FRONT_BEND_PX_*` 4 + 4.4 K to 8 px (the shared `BEND_PX_*` stay for the ion storm ring), kicked dust
  0.68, foot dust 0.72. `ShockFront=100` is now that look; captures of the round 1 ramp scene are pixel-identical to the
  round 1 200 % row.
- The Ion Cannon's two shock rings (`Draw_Ion_Blasts`, item (3) of the ion cannon strike above) are fronts too:
  `Draw_Ion_Front` draws `Ion::FRONT_PIECES` (72) pieces at 0.88 of the old ring box (the old band's centre), each on the
  ground under its own point and at its own depth, an upright kind 30 wall in the ring's own blue-white, LIGHT list,
  screen blend, near side `Ion::FRONT_PX` (56) px for ring 1 and 70 % of that for ring 2, far side 55 %, shrinking with
  `(1 - u)^0.6`; same timing and strength as the rings. No bend, kicked dust or foot dust. Before, the flat ring at the
  blast's own height vanished entirely when the strike's crater (soilfx) lowered the centre below the ground around it.
  The ion storm bolt's ground ring (`Add_Bolt_Strike_Corona`) and `Draw_Storm_Ring` are unchanged.


## 21. Ground fires (b48-fire-shading)

The FIRE1-4 ground flames, the sticky BURN-S/M/L flames on burning objects and the flaming infantry (FLAMEGUY) were never tagged by the explosion work: that tags only animation types some warhead lists in its explosion set and that are at least 36 px wide at K 0.36, and the fire types are spawned directly (napalm, burning objects, infantry) and are small. They drew as plain graded sprites.
Now (`ShaderFX::Tag_Fire_Anim`, `Ground_Fire_Size`, shaderfx.cpp "Ground fires"; look values `ShaderFxLook::Fire`): the sprite is lifted in `Fx_Fire_Colour` (fs_gpusprite.sc, explosion kind with progress above 1) with a pale hot core, deeper edges and a flicker hashed on the animation's stage; each fire gets a warm halo and core glow (LIGHT list, scaled by size); fires within 2 cells share one FLASH light (at most 8), a heat shimmer (clusters of heat 1.2 or more, at most 4) and a smoke wisp (heat 0.7 or more, at most 6 clusters). No light is added within 3 cells of a burning building or 1.5 of a burning vehicle (their spill light exists). Reduce flashes halves flicker and light. Fifty fires: at most 96 glow quads (two each), 8 lights, 4 shimmers, 12 puffs; estimate under 0.15 ms GPU, not measured. Limits: the sprite itself is still graded (dark at night; the glow carries it); dials untuned; built, not run.

## 22. Round of 2026-11-19 (i19-render-light; built, not run)

Fire glow stacking (FX3). Every fire drew its own halo (alpha 0.26) and core (0.42) as screen
blends, so a napalm field of a dozen overlapping flames went to white. Each fire's glow is now
shared out by the fires whose halo covers it: `local` = the sum of their sizes weighted by
`(1 - d^2/R^2)^2` (R = the halo radius x `LEPTONS_PER_HALO_PX` 7.5), and above `STACK_GAIN` 1.3 the
glow is scaled by `1.3 / local`. A lone fire is unchanged; a stack is at most about 1.3 single fires
bright at its centre and spreads across the stack. The cluster light's heat cap went from 3 to 2
(peak 0.34 instead of 0.44, reach 2.6 cells instead of 3.1).

Tracers (FX4). They existed but crossed a soldier's range in one or two game frames as one-pixel
lines. Now: speed 300 leptons a frame (was 1100; a 4-cell shot takes 3.4 frames), fade at the
target 1.5 frames (was 0.6), length 26 px (was 15), half width 1.0 px (was 0.55), rifle chance 0.6
(was 0.3; MG stays 0.85). Instant-hit cannons (class cannon with an invisible bullet, e.g. 120mm)
now throw one tracer every shot: 36 px, half width 1.6 px, strength 0.95. Visible shells keep
their own streak (Fx_Draw_Projectiles). Values: `ShaderFxLook::Gun`.

## 23. Damage, blood, repair, bullet hits and track depth (2026-11-19, l20-fx-damage; built, not run)

GPU world view only, render-only, on by default, no INI key and no option row. Code: `code/damagefx.h` (look values,
`DamageFxLook`) and `code/damagefx.cpp`; the sprite look is `Damage_Colour` in `fs_gpusprite.sc`. Strength: the
Developer page's "Damage, blood and repair" (`DamageEffects`, `DEVLOOK_DAMAGE`); bullet hit puffs and pock marks
follow "Tracers and impacts", the groove edges of marks follow "Material and normal relief". Nothing reads or writes
simulation state; variation is a hash of object ids, positions and frames. The classic CPU view is unchanged.

Standing damage (FX1). `DamageFX::Begin` / `End` in `tactical.cpp` round each building, vehicle, aircraft and
infantryman drawn (the four draw sites that also take weathering) tag their sprite records through
`GpuSprite_Set_Damage`; each record carries two more parameter texels (`DATA_TEXELS` 9 -> 11; zero on every untagged
record). Damage = (0.95 - health) / 0.85, clamped 0..1 (nothing above 95% health, full at 10%), times the slider.
The shader only darkens or greys the art's own colour, and house-colour pixels keep half of it, so nothing reads as a
different or disabled object: soft soot patches (at most 40% darker), smaller warm-black scorch blotches, thin crack
seams in a few regions, and from 35% damage small grey patches of bare metal. Patterns are value noise in the object's
own frame: the structure's screen offset from its centre, or for vehicles and aircraft the offset turned into ground
axes through the 2:1 projection and rotated by the hull facing, so marks stay on the hull as it turns. Seeded by the
object id, so they are stable for the object's life and grow as health falls. Infantry (mode 1): from about half
health a few dark red flecks (at most 9% of pixels at 10% health). Cyborgs take the metal look at 60%. Cloaked or
stealthed objects take nothing.

Hit scorch. `DamageFX::Object_Hit` (combat.cpp, beside `ShaderFX::Object_Hit`) remembers the point of a structure,
vehicle or aircraft facing the blast (within 0.7 of its size, lifted 12/32 leptons) with the hull facing at that
moment. For 45 game frames the sprite shader darkens a blot of 3 px + 1.5 per damage tier (x1.6 on structures) there,
glowing orange for the first quarter; it turns with the hull. The existing flash and cooling hot spot (section 6) stay.

Sparks at red health: vehicles and structures at or below `ConditionRed` throw a burst of 3 sparks for 8 frames every
45 to 105 game frames (by hash) from a spot on the object that changes each burst. The simulation's own spark and
smoke anims and CombatFX's damaged-unit smoke stay; no extra smoke was added.

Bridges: a detonation on a bridge deck (`isbridge` in Explosion_Damage) gets a flash, a cooling hot spot and a scorch
on the deck (WORLD list, after the sprites) that fades over 3 s.

Blood (FX6). An infantry kill that is not a cyborg, not a fire death and not an EM pulse leaves, beside the existing
9 s stain, a pool spreading to 8 px half width (flattened 2:1, in over 1.6 s) with four drops thrown away from the
blast, fading over the last 60% of 40 s. None on bridges or water. The game has no gore or violence setting to follow
(nothing in the rules, options or source); the slider at 0% removes it.

Repair (FX7). Once per game frame `Track_Repairs` reads every vehicle: its strength rose within the last 30 frames and
it is either in radio contact with a building with `UnitRepair=yes` (a repair depot) or was hit by a repair weapon (a
negative-damage warhead through Explosion_Damage) in that time. Then the weld level rises 0.35 a frame (falls 0.08 when
it stops). A torch spot on the hull, moving every 6 frames, shows a flickering blue-white glow, five sparks and a
FLASH light (0.40 x level, 1.4 cells). While welding, the damage marks lose 35% of their strength. Self-healing is not
counted (no depot, no repair hit).

Bullet hits (FX5). The PIFF and PIFFPIFF animations (the small-arms warheads' hit art) are left undrawn on GPU frames
when they land on the ground: not on water, not above a bridge, not more than 48 leptons up, no vehicle, aircraft or
structure within 96 leptons (a hit on metal keeps its sprite and gets the hit flash). Each new one (PIFFPIFF: three,
spread up to 40 leptons, 2 frames apart) draws by the surface of its cell: two small puffs (soil, Tiberium-tinted,
snow, ice white or stone grey; 0.5 s) and a pock mark (2.4 px, dark, 1.8 s, gone over its second half); road, rail,
rock and pavement add two sparks and a pin-point flash. CombatFX's own impact sparks and dust stay as before.

Track depth (FX12). Each GPU track, tyre and footprint segment (`Vfx_Gpu_Segment` in partsys.cpp) is drawn as a groove:
a dark line one pixel toward the sun (the wall in shadow) and a light line one pixel away (the wall facing the sun),
as strong as the mark times how square the mark lies to the sun. The sun is the sun shading direction in ground axes;
without sun shading (option off, Classic look) a fixed upper-left key at 60%. Snow takes a white light edge.

Limits: every look value is a guess, untuned; nothing has been seen on screen. The hull rotation assumes the pattern on
top surfaces; on tall sides it smears. Damage marks need true-colour frames (the default). The PIFF replacement is by
name prefix, so a mod that renames the art keeps its sprite. Structures being repaired with the wrench get nothing new.
Caps: 240 sparks, 24 welds, 96 blood pools, 160 pocks, 32 bridge hits a frame.

## 24. Shader flames, surfacing earth, gas billows, Firestorm generator and radar dishes (2026-11-19, l20-fx-fire; built, not run)

GPU world view only; the classic view draws its sprites as before. Render-only: nothing is written to the simulation and
no simulation random number is drawn (variation is `ShaderFX::Hash` of animation, particle, building and dig ids). Each
look has a Developer page scale (`devoptions.h`): new rows "Shader flames" (`[Developer] Flames`), "Burrowing earth"
(`BurrowDirt`) and "Radar dishes and Firestorm generator" (`StructureEffects`); the gas billows and the vein fade use the
existing "Tiberium glow" row. All default to 1 and are inert unless `[Debug] Developer=yes`.

### 24.1 Flames replace the fire sprites (FX2)

- Which sprites: every animation `Ground_Fire_Size` knows (FIRE1-4, BURN-S/M/L, FLAMEGUY, and whatever `SmallFire`,
  `LargeFire`, `FlamingInfantry` name): the fires napalm and flame weapons leave, burning trees (`TreeFire`), burning
  structures (`OnFire`, the damage fires of `BuildingClass`), burning wreckage. Every particle with `BehavesLike=Fire`
  whose warhead has `Fire=yes` (the `FireStream` of the flame tank and Devil's Tongue). The Chem Spray stream has no
  warhead and keeps its green sprite.
- How: `AnimClass::Draw_It` asks `ShaderFX::Flame_Anim` first (only when the sprite itself would be drawn: detail level,
  fog rule, not invisible). It reads the bounds of the frame the sprite would show now (`ShapeSet::Get_Rect`), places an
  upright quad on the frame's bottom row, `WIDEN` 1.15 x its half width and `HEIGHTEN` 1.25 x its height, and draws
  `fs_cfx.sc` kind 20 there on the LIGHT list (alpha blend, ungraded, depth tested at the animation's own point plus its
  `ZAdjust`). Size and position follow the frame bounds over `SMOOTH_S` 0.10 s (render-side track per animation id), so
  the flame grows, flickers and dies on the art's timing and covers the ground the sprite covered. A blank frame draws
  nothing. Flaming infantry keep their sprite (the soldier) with a flame of 0.75 of the frame over it. A fire particle is
  a ball of flame (kind 20, mode 1) with the radius 0.55 x the frame's larger side, cooling as its state runs out.
- The shader: two noise layers scrolled upward, tongues tapering and breaking up toward the top, a sway that grows with
  height, a hot core low in the middle (dark red, orange, yellow, near white), embers rising past the tips in 4 px
  columns. Premultiplied with alpha at 0.78 of the light, so a flame brightens what is behind it and stacked flames do
  not wash out. Reduce flashes halves the flicker.
- Kept from section 21 and 22: the halo and core glows with the stacking share (FX3 cap unchanged), the merged cluster
  lights, shimmer and cluster wisps. New: a flattened warm patch of ground light under each fire (`POOL_A` 0.20 x the same
  share and flicker, radius 1.15 halos) and a two-puff smoke wisp off the top of each flame (`MAX_SMOKE` 48 a frame).
- Caps: 160 flames and 400 fuel balls a frame; past them the sprite is drawn. Constants `ShaderFxLook::Flame`.

### 24.2 Surfacing (FX8)

A surfacing (and, at 0.6 strength, a dive) now cracks the ground: `fs_cfx.sc` kind 19 mode 2, seven jagged branching
cracks running out to 1.9 W over 0.55 s and staying until the site fades. Surfacing heaps are low lips of spilled earth
(0.38 of the old height, 1.35 x wider) instead of mounds. The crust bursts: 14 + W / 3 extra clods in the first 0.35 s,
thrown 2 to 3.6 W high and landing 0.6 to 2.2 W out, and a ring of nine dust puffs blown out to 2.1 W over 1.3 s. The dark
hole closes 0.9 s after the unit is out (was 1.2). Dives are otherwise unchanged. Constants: `ShaderFxLook::Dig`
`CRACK_*`, `SURFACE_*`, `BURST_*`.

### 24.3 Tiberium gas billows (FX9)

Kind 8 builds the cloud from a core and five rounded lobes that wander slowly round it (summed soft fields), with
domain-warped noise turning inside and each lobe lighter on top. The C++ passes the Tiberium scale as p3: 0 is the old flat
cloud, 1 the billows. The cloud covers the same cell for the same life and keeps the 0.30 minimum while it damages.

### 24.4 Firestorm generator (R10)

From the generator's active animation (drawn only while it is powered, seen and not hidden): energy fronts crawl up both
coils toward the green tip lights (the sonic band shape, 17 px, green 0.45/1.0/0.72), the tips glow, and while its house's
Firestorm wall is up the coils run brighter and faster (alpha 0.22 to 0.55), the tips swell (4 to 7 px), a soft green
glow (34 px) sits over the generator and a light of 0.30 reaches 2.2 cells. The wall level is followed over 1.2 s. Tip
offsets were measured on GAFIRE_C / GTFIRE_C. Constants `ShaderFxLook::Generator`.

### 24.5 Radar dishes (R9)

Rebuilt in 0.2.22 (lane l22-radar, design `_triage/k22-radar-smooth.md`; built, not run). The 0.2.8 version never
reached the screen: it tested the animation's `xObject` for a building with `Radar=yes`, but `BuildingClass::Create_Anim`
never attaches the active animation, so `xObject` is always NULL. It also only laid the next frame over a solid current
frame (the old outline popped away at the end of each step), and its share `(Rate - Timer + alpha) / (Rate + 1)` started
every step at 1/(Rate+1) instead of 0.

Now the GDI and Nod radar dishes cross-fade between consecutive art frames at render rate.

- Which animations: a name list, `SpriteFx_Anim_Blends_Frames` (`spritefx.cpp`): `GARADR_A`, `GARADR_AD`, `NARADR_A`,
  `NARADR_AD`. The theatre picks the SHP (`GTRADR_A` / `GARADR_A`, `NTRADR_A` / `NARADR_A`), so both theatres are covered.
- Gate: GPU world view and the Modern HD look (`SpriteFx_Active`), and the options row "Smooth radar dishes" (Video,
  Quality group; `[Video] SmoothStructureAnims`, default on). The CPU drawer and the Classic 1999 look draw one frame as
  before. The gate is the look, not the ruleset.
- Share: `(Rate - 1 - Timer + alpha) / Rate`, clamped to 0..1, with `alpha = RenderInterp::Alpha()`; the drawn timer runs
  from `Rate - 1` down to 0. The `StructureEffects` developer look scales it. It is rounded to 1/255 so both passes use the
  same value.
- Two passes in `AnimClass::Draw_It`. The current frame is tagged kind 12 (`GPU_FX_FRAME_FADE`): `Emit_Fx` (`gpusprite.cpp`)
  resolves the next frame's place in the 8-bit atlas, its size and its offset against the current frame, and the shader
  keeps a pixel whole where the next frame covers it and multiplies it by `1 - share` where it does not (a pixel faded to
  nothing is discarded, so it leaves no depth). The next frame is then drawn over it with kind 11 at `share`, one depth
  step nearer. For hard-edged art this is an exact cross-fade: `1 - s` of the old frame and `s` of the new one at every pixel.
- Loop: the Nod wrap (23 to 0) and the GDI ping-pong ends are followed. The damaged GDI animation has no `Start=`, so it
  sweeps frames 0 to 29 (healthy and damaged art); the step between 14 and 15 is not blended.
- Low power: the active animation is disabled (`AnimClass::Disable`) but its timer still runs down to 0. While disabled
  the share is `(Rate - Timer) / Rate` with no render phase, so the dish coasts to its next frame within one step and
  stands there; when power returns the stage advances to that frame at share 0. A paused game holds the share
  (`RenderInterp::Alpha` stays at 1 between ticks and while a dialog is up). Under the Definitive rules the dish holds
  the same way for the whole of an EM pulse stun and while the radar is switched off (`unit_behaviour.md`, "Structure
  animations hold while a structure is down").
- Not while the building is see-through (`TranslucencyLevel` not 0, for example while it cloaks): two half-clear passes
  would leave a ghost of the old frame, so the dish steps as stock then.
- Depth: the dish is drawn with depth test and no depth write (`SHAPE_ZREAD`), so neither pass leaves depth behind.
- Only read: stage, timer, rate and step. Nothing in the simulation, the saves or the CRC changes. `art.ini`, `rules.ini`
  and the SHP files are untouched.

Limits. Both dish records carry a sprite effect, so neither takes the wet-weather film: in rain the turning dish is dry
and turns wet when it stops (not seen). A TC32 record of a dish frame cannot carry the coverage lookup, so it is drawn
whole (lay-over only); the dishes are not known to have TC32 frames. A frame of 256 pixels or more on a side also falls
back to lay-over. On the Nod dish (15 degrees a step) the mid-step picture shows both rims faintly and a double feed arm,
worst edge-on; see `_triage/k22-work/radar/radar_proof.html`.

## 25. Contrails, damage smoke trails and volumetric gas (2026-11-20, q20-display; built, not run)

The rule: a healthy aircraft, the dropship included, leaves a thin pale contrail and a clean engine glow; fire and dark smoke mean damage.

- Aircraft (`Draw_Aircraft`, `ShaderFxLook::Air`): the GDI heat trail is now a contrail: pale (0.86, 0.91, 0.98), alpha 0.20 (was warm orange at 0.22), up to 52 px long (was 30), half width 1.3 px (was 2.4), 4 px when hovering. The Banshee keeps its blue plasma glow at alpha 0.34 (was 0.42). At yellow health or worse the contrail is not drawn; the engine glow stays.
- Orca fan jets (`ShaderFxLook::Jet`): pale blue (0.74, 0.86, 1.0), was orange (1.0, 0.78, 0.50).
- Dropship vapour (`ShaderFxLook::Dropship`): puffs 3 to 9 px (were 5 to 16), alpha 0.14 (0.16), no glowing core (HOT_A 0), cool colour (0.88, 0.90, 0.94). The pale blue jets and ground light of FX13 stay.
- Damage smoke trails (`combatfx.cpp Fx_Damage_Emitters`): an aircraft in flight or a vehicle on the move at yellow health or worse leaves a puff every game frame (aircraft) or every other (vehicles), so the smoke forms a trail. Yellow: grey (tone 112, alpha 64, 2.5 to 9 px). Red: dark (tone 34, alpha 120, 3.5 to 12 px) with the warm under-glow, and an orange flame lick (Fx_Glow 255, 125, 35) on 55 percent of the puffs. Standing vehicles and buildings keep the old occasional smoke. These particles are render-side (CombatFX's own random numbers) and draw in both views.
- Gas clouds (fs_cfx.sc kind 8, `Particle_Cloud`): rebuilt as a volume. Seven billows stand on the cell diamond at different heights, one on top; each is a soft sphere lit by the world sun (`Soil_Light`, view axes, so it agrees with the soil and goo), darkened by up to 40 percent where other billows lie between it and the sun, darker underneath and with a bright rim on the sun side. Where billows overlap the nearer one (lower on screen) wins. Each billow's edge is torn by noise that rolls with it, the billows breathe and wander slowly, and streaky wisps drift outward from the edge and thin out. The quad is 76 x 68 px, its middle a third of the half width above the cell centre; alpha at most 0.55 (`GAS_A`, was 0.50), so units show through. Limits: the TiberiumGlow developer look no longer scales the billows (its slot carries the sun); the cost is about seven noise lookups and seven billow tests per pixel per cloud, capped at 300 clouds. Never seen on screen.

## 26. Gas clouds that move like clouds (2026-11-20, r22-clouds; not built, not run)

Which clouds. Every poison or gas cloud in the game is a gas particle: `BEHAVIOR_GAS` (`GasCloudM1/M2` forming, `GasCloud1/2`, `GasCloudD1/D2` dissipating; the `Gas` warhead's `GasCloudSys`, spawned through `GasSystem` in combat.cpp, used by the Chemical Missile's `ChemLauncher` and anything else carrying the `Gas` warhead) and `BEHAVIOR_WEAKGAS` (firestrm.ini `GasPuffSys` -> `WeakGasCloud`, `WeakGasCloudD`). The CPU drawer shows their `CLOUD1`/`CLOUD2` sprite frames (`ParticleClass::Draw_It`); the GPU world view replaces the sprite with `ShaderFX::Particle_Cloud`. The Chemical Warrior's spray is a fire-type particle stream (`ChemSprayStream`, `CHEMFLAM`), not a cloud, and keeps its flame path; `CHEMSPLT` is an impact animation.

Modern HD look (`SpriteFx_Active()`): gas clouds use a new kind, fs_cfx.sc 21 (`GPU_CFX_GAS_HD`, `Gas_Cloud_Hd` in shaderfx.cpp). The shader samples a density field at each pixel's field point: p2 / p4 hold the field point at the quad middle, and the pixel's offset is added. `Gas_Anchor` keeps that point per particle ID (render-only): it is the particle's absolute world pixel where it was first drawn and stays with the particle while the simulation moves it (`GasDrift` up to 5 leptons a frame on each axis, sinking, any wind), so the pattern travels with its cloud and the camera scrolls over it. A later stage takes over the field of the particle it replaced (the nearest just-gone particle whose `NextParticle` it is, at its `NextParticleOffset`), so the chain does not jump. Clouds that start together share one field and drift apart slowly. Entries not drawn for 45 game frames are dropped; a cloud that comes back into view after that gets a new field point. The camera zoom magnifies the drawn view (observerzoom.h), so the field is in world pixels at every zoom. The field is fractal noise (30 px features) domain-warped by a second noise whose own offset drifts with time, so the gas rolls and folds; the whole field rises about 1.5 px a second and leans downwind (the render wind, `IonStormClass::Render_Wind`, the scenario's `WindDirection` when set; screen angle in the seed). Each cloud's envelope is a rounded billow standing on its cell (quad half width 42 px, `GAS_HD_HALF_W_PX`, so neighbours on a 48 px cell grid overlap), its top leaning downwind; deep inside it the gas is dense, toward the edge it breaks into wisps cut by finer noise. Alpha is 1 - exp(-1.45 x density x strength), so stacked clouds composite as one field of summed density instead of stamped sprites. Light: brighter where the field thins toward the sun (one extra sample toward Soil_Light's sun), darker underneath and in the thick core, paler in thin wisps; tinted by the sun colour and graded with the world (WORLD list). Depth as before (hardware test, the particle's own depth line).

Life: a chain of gas stages is one cloud. Only a type that is not purely a later stage (some type names it as `NextParticle` and no particle system holds it) thickens in (first 12 percent of its life, `GAS_HD_FADE_IN`); only a type with no `NextParticle` fades out (last 35 percent) and erodes (last 60 percent, `GAS_HD_THIN`, passed as the age: the coverage threshold rises so the cloud breaks into wisps before it goes). While a stage still damages, erosion is held at 0.3 and the strength floor of 0.30 stays. Stock gas damages to the end of every stage (`FinalDamageState` defaults to `EndStateAI`), so in stock the last stage only frays to 0.3 and ends at the floor strength, as kind 8 did. Animation runs on the render clock (`Clock()`, held while paused).

Unchanged: Classic look in the GPU world view keeps kind 8 (section 25), the CPU drawer keeps the sprites, budget 300 clouds. Cost: pixels outside the envelope are discarded before any noise; inside it, 13 value-noise lookups (4 fBm and 1 plain) per pixel per cloud (kind 8: up to 7 fBm and 49 billow tests). The quad is 84 x 76 px, so at most 300 clouds a frame cost about 1.9 million fragments before the envelope cut. Shape data is per vertex (no uniform array), inside the shared 12000-quad limit of gpucfx; past 300 clouds a frame the rest draw their sprites as before. Limits: the field rises slowly inside the cloud by its own motion; the render clock wraps every 10000 s, a one-frame jump in the pattern.

## 27. Track marks on each vehicle's own gauge (2026-11-20, s22-tracks; not built, not run)

The user: "Harvester tire tracks are wider than the actual unit model is, seen most obviously in diagonals."

Cause. drive.cpp gave every vehicle one of four fixed widths (10, 14, 18 or 20, by a type list and `Is_Heavy_Vehicle`),
and `GroundMarkSystem::Render_Ground_Marks` drew two lines Width x 4 leptons either side of the centre: 1 px wide, a
second pixel at width 16 or more, and the 1 px groove walls of FX12 (section 23) outside that. The Harvester had 20, so
its lines ran 160 leptons apart. Its voxel puts the tread centres 101 leptons apart and the treads' outer edges 130
apart; the widest part of the hull is 145. The projection was right: a point of the voxel model on the ground plane and
the same point laid out in leptons and run through `Rectangular_To_Isometric` land within 0.003 px of each other at all
32 facings, so the fault was not a rotated sprite, a screen-pixel offset or a decal snapped to cells.

Harvester, screen pixels across the track direction (`_triage/s22-work/tracks/facings.csv` has all 32 facings):

| Facings (Dir256) | Screen direction | Tread outer edges | Old marks, outer | New marks, outer |
|---|---|---|---|---|
| 32, 160 | right, left | 8.6 | 14.6 | 9.6 |
| 0, 64, 128, 192 | the four diagonals | 10.9 | 17.4 | 11.9 |
| 96, 224 | down, up | 17.3 | 25.2 | 18.2 |

Why the diagonals show it most: across a diagonal track the ground is foreshortened to 0.63 of its full screen length,
but about 4 px of every old mark (line, extra pixel, two groove walls) were screen pixels that do not foreshorten. The
old marks were 1.59 times the tread span on the diagonals against 1.46 times on the verticals. On the horizontals (1.69
times) the lateral axis is the screen's vertical, which the hull's own height covers; on a diagonal the hull stands up
and away from the near track, and its overhang shows beside the hull. The new marks are the tread span plus the 1 px of
anti-aliasing at every facing.

What draws the marks now:

- `GroundMarkSystem::Track_Gauge` (partsys.cpp) returns a `TrackGauge` (partsys.h): `Left` and `Right`, the middle of
  each contact strip in leptons from the centre line (positive to the vehicle's left), and `Contact`, the strip width
  (8 to 96). It measures each voxel body once and keeps the result per voxel library until the marks are cleared at a
  new game. Measurement (`Measure_Track_Gauge`): the lowest voxel of every column with the HVA's first frame applied;
  those within half a voxel of the eighth lowest are ground contact; contact is counted per row across the hull; rows
  with at least a third of the busiest row's count are strip rows; the outermost run of strip rows on each side is a
  tread or wheel strip. One narrow run on the centre line makes a single strip (the motorbike); one run across the
  whole hull is split into its outer quarters. A voxel-space unit is one screen pixel across, 256 / (24 x sqrt 2) =
  7.54 leptons. A model whose HVA sets it off centre (Weed Eater, UTNK) keeps that offset, and its marks follow it.
- A vehicle without a voxel keeps the old widths (`Fixed_Track_Gauge`, contact 8 or 15 leptons).
- Each mark is one band per strip, 52 leptons long along the facing at the strip's offset. Band width is `Contact`
  carried through the 2:1 projection and taken square to the band's screen direction. GPU world view: `Vfx_Gpu_Band`,
  a line of that half width with the groove walls on its two edges (`Vfx_Gpu_Groove` takes the wall distance; tyre and
  boot prints keep 1 px), its middle up to 30% lighter once it is wider than a pixel. CPU drawing in Modern HD: up to
  six 1 px lines spaced across the strip. Colour, strength, lifetime and where marks are laid are unchanged.
- Snow prints (section 18) use the same gauge: each dab is a ground disc of the strip's width (screen radius
  Contact / 2 x 0.1326 px, half that down the screen), laid every min(36, 0.75 x Contact) leptons.

Measured gauges, leptons (`_triage/s22-work/tracks/gauges.csv` has all 33 extracted drive models; the proof sheet
`tracks_proof.png` shows HARV, TTNK and BGGY at 8 facings, old and new, with the contact strips outlined):

| Model | Strip middles (left, right) | Strip width | Old line spacing |
|---|---|---|---|
| HARV | 55, -46 | 29 | 160 |
| MCV | 94, -98 | 41 | 160 |
| APC | 63, -64 | 38 | 112 |
| TTNK | 48, -55 | 44 | 144 |
| SONIC | 68, -66 | 37 | 144 |
| ART2 | 58, -54 | 45 | 144 |
| LPST | 57, -66 | 36 | 144 |
| BGGY | 60, -59 | 47 | 80 |
| BIKE | -2 (one strip) | 22 | 80 |
| WEED | 39, -90 | 30 | 160 |
| 4TNK | 63, -68 | 37 | 160 |
| MLRS | 47, -46 | 26 | 112 |

Render only: the gauge cache and the marks are client state, nothing is saved, no random numbers. Rulesets: the marks
are a Modern HD presentation feature in every ruleset, as before.

Limits: not built, not run. Turrets and the animation's later frames are not measured. Where two of the CPU path's
lines meet, a pixel can be blended twice. A vehicle covering more than its snow dab spacing in one frame leaves gaps
between snow dabs. Marks still lie flat in the projection on slopes, as before. Walkers' footfalls are unchanged.

## 28. Burning trees spread, rain on fire, jumpjet trails (2026-12-03, fire-1277)

### 28.1 Burning trees (render only, `treeburn.h`, `shaderfx.cpp` Burning trees)

A tree's fire is still one animation (`TerrainClass::Catch_Fire`: `TreeFire=FIRE2,FIRE1` with 252 or 250 loops, then
FIRE3). In the GPU world view it is no longer one flame at the tree's centre: `TreeBurn::Pick_Spots` lays up to 10
flames (`MAX_SPOTS`) on the foliage of the tree's sprite frame (cells of 16 px, widened until they fit, a cell needs
45 percent cover) and orders them by distance from the ignition point, upward distance counting 0.55. The point is the
burning neighbour that lit it (`TerrainClass::AI` spread), else the blast that hit it (`Hit_Prepare`), else the tree's
foot; `ShaderFX::Tree_Lit` records it with the game frame. `Spot_Level`: the first flame starts at 30 percent size,
flame i is lit at 420 x i / (n - 1) game frames (`ENGULF_FRAMES`, 28 s) and grows over 75 frames; during the last link
of the animation chain they go out in reverse order. Each flame is the shader flame (kind 20), half width 0.85 and
height 2.4 x the spacing, each sorting 3 depth units (`TREE_DEPTH_MARGIN`) in front of its own tree's sprite at
the flame's top row, so nothing nearer than the tree is drawn over by it. The fire's glow, ground pool and light (`Gather_Fires`)
take the burning share. Budget: 2400 tree flames a frame (`Flame::MAX_TREE_FLAMES`), apart from `MAX_FLAMES`. A tree
seen burning without a record (a loaded game) is drawn engulfed. Falling rain (render state) shrinks every shader flame
by up to 30 percent (`RAIN_SHRINK`), except a flaming soldier's.

### 28.2 Rain weakens fires (simulation, `raindouse.h`)

`IonStormClass::Sim_Rain_Level` is the director's precipitation 0..1024 (with a gameplay ion storm's rain), a pure
function of Frame, the weather seed and [Weather]; 0 on snow maps. The Video page's atmosphere events are not read. A
fire animation (Damage above 0, no warhead or a fire warhead; not INVISO, meteors or flaming infantry: FIRE1-4,
BURN-S/M/L) loses rain x 6 extra loops at each loop end (fraction by a hash of its ID and Frame), its damage per step is
cut by up to 50 percent, and a burning tree's chance to light a neighbour by up to 75 percent. Dry, every value is
bit-identical to before. A stock tree fire lasts about 10 minutes and kills its tree (strength 25) in about 110 s; in a
downpour the fire is out after about 1.5 minutes having done about 10 points, so the tree survives; light rain (about
a third) only shortens it.

### 28.3 Jumpjet infantry trails (render only, `Draw_Jumpjets`)

A flying jumpjet soldier (`IsJumpJet`, height above ground) gets the GDI aircraft look at its scale: the Orca jet at
0.6 size under the pack (28 leptons behind the body, 7 px up, from the JUMPJET.SHP fly frames), leaning aft with speed,
the pale contrail of `Draw_Aircraft` (6 to 40 px with speed, strength 0.45 against the jets' 0.2, none at yellow
health or worse) and a 2.6 px hot spot. Speed comes from the aircraft tracker (`Track_Air`, which now also follows
flying jumpjet infantry; `Air_Track_Step` spreads a move over the game frames a skipped view frame missed, so the speed
is per game frame). Constants:
`ShaderFxLook::JumpjetTrail`. Budget 160 a frame.

Bench keys (viewdiag.cpp): `BurnTrees<n>=x:y:radius:frame`, `Jumpjet<n>=x:y:toX:toY:frame`, `TreeBurnOff=yes` and
`JumpjetTrailOff=yes` (the look before, for pictures).

Measured on terrace.map (five trees lit at once, about 200 strength each): dry, the fires burn on past frame 2600 and take
about 6 points per tree per 400 frames; at `Intensity=50` they are out between frames 2140 and 2540; at
`Intensity=100` between 1340 and 1740, with half the damage. Dry and with no fire burning, a 900-frame run gives the
same frame checksums as 26.11.27.

## Lingering contrails (2026-12-14, branch contrail-3200, not merged)

`Draw_Contrails` (shaderfx.cpp, shape kind 32, `GpuCfx_Corners`) draws a pair of trails per aircraft from points laid in the world. `ShaderFxLook::Vapour` holds where each hull sheds them (measured on the stock voxels), colour, night share, crowd dimming, drift and depth clearance; `code/contrail.h` holds life (`LIFE_TICKS` 210), spread, meander, the speed gate and the push of an aircraft flying through (`Stir`, `STIR_REACH`, `STIR_PUSH`). Each point is drawn as a piece of ribbon while fresh and as a loose puff once old, torn or folded (`Contrail::Loose`). The trail follows the body's lift over tall structures (airclear.h) and is cleared with the scenario and on load. Cost with 100 aircraft in view at 4K: about 2.2 ms of CPU a frame (alternating runs, 2026-12-14). Known limit: a trail tints an aircraft passing in front of it, because aircraft bodies write no world depth. Bench: `[Benchmark] ContrailOff=yes`, `DriveCross=<x>`. Scene: `F:/SUN-DEV/work/_scratch/contrail-3200/run.sh`.

## Crusher rollers of the Devil's Tongue (2026-12-21, branch roller-6401; built, seen in isolated runs)

`rollerfx.h/.cpp` draws what a contact weapon (`tertiary.h`, `TertiaryWhileMoving=`) does; its numbers are in `rollerfxmath.h`, tested by `tests/rollerfxmath`. All of it is presentation: the simulation reports each bite through `RollerFX::Bite` and reads nothing back.

- Drums: `SUBTANKWH00..15.VXL` (made by `tools/vxlmotion/rollers.py`, one groove pitch, only rising). Loaded by `Wheel_Set` in unit.cpp. Variant 0 is drawn at rest too, because the stock model has no grooves; the voxel cache key takes variant + 1, so key 0 stays the stock model's. Speeds in variants a second: driving 45, burrowing (dig-in to levelling out) 120, biting 180; 0.3 s up, 0.45 s down, at most 3.5 variants a picture. The clock is real time and stops when the game does. Rest while disabled. Needs "Smooth animation"; not in the Classic view.
- Metal (vehicles, cyborgs, structures `DamageFX::Structure_Material` calls metal or steel): 5 sparks a bite (9 with Strong, none with Off), now and then an ember, a 7 px warm glow. Masonry: a dust puff, two clods, a spark in about one bite of three. Wood and sandbags: dust and clods. Flesh: nothing here; the kill keeps the usual spray and stain.
- Steady, not shots: a bite's sparks start spread over 7 frames and its glow rises and falls over 14, so a run of bites adds up to an even stream and an even glow.
- Place: the pinch line (188 forward, 72 up, at most 70 to the side the target is), through the locomotor's draw matrix, so it follows ramps and the pitch while levelling out.
- Shudder: 0.020 rad pitch on metal, 0.018 on masonry (about half a pixel at the nose), a little roll; none on flesh and wood.
- Left out for these bites (`RollerFX::Is_Bite`): muzzle glow and smoke, chatter's shot note, `CombatFX::Impact`, and for hits that do not kill the hit flash, hit scorch and impact sparks. Kills react as always.
- Limits: 96 bites remembered, 360 shapes a frame. Strength follows "Tracers and impacts" on the Developer page. A benchmark run logs `BENCH rollers` every 128 frames with the bites by material and the shapes drawn, and `Wheels: SUBTANK turns its drums with 16 variants` once.

## Nuclear detonation demo (2026-12-26, branch emp-pulse-1226; demo only, not a buildable superweapon)

GPU world view combat effects + benchmark harness showcase (`fs_cfx.sc` kind 40 `GPU_CFX_NUKE`, `code/nukefxmath.h`, `ShaderFX::Nuke_Detonation`, `Draw_Nuke_Detonations`, `Nuke_Lights`, and `[Benchmark] NukeDemo=<frame>:<x>:<y>[:<radius_cells>[:<damage>]]` in `code/viewdiag.cpp`; tested by `tests/nukefxmath`). Intentionally not registered in `rules.ini` `[SuperWeaponTypes]`, sidebar cameos, or AI superweapon targeting.

- Default area of effect matches the 11-cell EM Pulse cannon (`radius_cells = 11`, `373.34 px` horizontal ground radius, `746.7 px` wide).
- Multi-stage visual timeline (`NukeFxMath`):
  1. Atmospheric re-entry (`-14..0` frames): descending hypersonic warhead streak (`GPU_CFX_RAIL` + `GPU_CFX_JET` + `GPU_CFX_GLINT`) and growing pre-impact ground thermal spot.
  2. Bhangmeter double-flash (`0..26` frames): two-peak optical flash (prompt peak -> hydrodynamic opaque shock minimum -> broader thermal peak) driving central `GPU_LIGHT_FLASH` lighting and atmospheric bloom; replaced by a single smooth <= 0.50 swell when `Accessibility/ReduceFlashes=Reduced`.
  3. Ground Zero molten crater & charred radial apron (`0..260` frames, `GPU_CFX_NUKE` submode 2 in `GPU_CFX_GROUND`): sun-relieved crater bowl with cooling incandescent trinitite/magma fracture fissures inside a radial blast ejecta scorch apron (`Map.Deform_Terrain` deforms Ground Zero on detonation).
  4. Full-AOE supersonic Mach shock dome, Wilson condensation vapor cloud & ground dust wall (`0..42` frames): a 32-slice smooth 3D dome (`GPU_CFX_NUKE` submode 1 in `GPU_CFX_LIGHT`) expands via Sedov-Taylor deceleration to exact `1.00 * full_px` (`11.0` cells) at `+26` frames, displaying a fleeting white transonic Wilson vapor sheet (`1.5..16.5` frames), a compressed thermal shock rim, `GpuPost_Fx_Scene_Ring` N-wave refraction, a 32-piece terrain-climbing scoured dust/fire-skirt wall (`GPU_CFX_SHOCK_FRONT`), 22 surging ground billows, and six travelling wavefront lights.
  5. 3D boiling core fireball & 30-degree isometric 3D raymarched Mushroom Cloud (`0..48` and `6..221` frames, `GPU_CFX_NUKE` submodes 0 and 3): a 3D convective fireball (`~44 %` of AOE) boils with cooling dark slag seams and lifts off Ground Zero into a 15-step front-to-back volumetric raymarched 3D mushroom plume (`Nuke_Mushroom_Field3D`: 3D toroidal vortex cap with recessed concave underside cavity, protruding 3D `Billow3` cauliflower cumulus lobes, 3D twisted cylindrical updraft column, 3D ring-torus Wilson condensation collar foreshortened at 30 degrees, 3D ground afterwind dust torus, directional 3D sun self-shadowing, warm crater under-lighting, per-ray 3D hit-depth sorting in `GPU_CFX_LIGHT`, and 18 world-space 3D inward-spiraling base dust puffs in `GPU_CFX_WORLD`).
- Synchronized radial blast devastation (`Regress_Bench_Tick`): across ticks `0..26`, `Blast_Band_Radius_Leptons` sweeps concentric rings out to `radius_cells * 256` leptons (`0` outside `radius_cells`), applying circularly attenuated `HE`/`Fire` damage once per object right as the Mach front arrives, igniting trees away from Ground Zero (`Tree_Lit`), shattering walls/barrels, and rocking surviving outer-ring armor.

## Liquid Tiberium missile blast demo (2026-12-26, branch emp-pulse-1226; C&C 3-inspired demo only, not a buildable superweapon)

GPU world view combat effects + benchmark harness showcase (`fs_cfx.sc` kind 41 `GPU_CFX_LIQTIB`, `code/liqtibfxmath.h`, `ShaderFX::Liquid_Tiberium_Detonation`, `Draw_LiqTib_Detonations`, `LiqTib_Lights`, and `[Benchmark] LiquidTibDemo=<frame>:<x>:<y>[:<radius_cells>[:<damage>]]` in `code/viewdiag.cpp`; tested by `tests/liqtibfxmath`). Intentionally not registered in `rules.ini` `[SuperWeaponTypes]`, sidebar cameos, or AI superweapon logic.

- Default area of effect matches the 11-cell EM Pulse cannon and Nuke Demo (`radius_cells = 11`, `373.34 px` horizontal ground radius, `746.7 px` wide).
- C&C 3 ("Ichor-LQ" / Temple Prime Sarajevo / Catalyst) visual & battlefield timeline (`LiqTibFxMath`):
  1. Pressurized Liquid-Tiberium warhead descent (`-14..0` frames): descending emerald-chartreuse wake (`GPU_CFX_RAIL` + `GPU_CFX_JET` + `GPU_CFX_GLINT`) shedding glowing green droplets (`GPU_CFX_MOTE`) onto a growing Ground Zero emerald resonance glow.
  2. Sub-critical implosion pinch & exothermic flash (`0..24` frames): `3.5`-frame inward-converging emerald compression ring and lightning arcs releasing into a white-mint/neon-emerald flash (`<= 0.50` under `Accessibility/ReduceFlashes=Reduced`).
  3. Bubbling Liquid-Ichor crater cauldron & radial crystal-vein fractures (`0..260` frames, `GPU_CFX_LIQTIB` submode 2 in `GPU_CFX_GROUND`): boiling bioluminescent emerald liquid pool inside a vitreous jade rim with branching radial emerald crystal veins (zero grey nuclear ash scorch apron).
  4. Full-AOE neon-emerald exothermic 3D shock dome, pressurized liquid splash jets & crystal shrapnel (`0..42` frames, `GPU_CFX_LIQTIB` submode 1 in `GPU_CFX_LIGHT`): 32-slice smooth 3D dome reaching exact `1.00 * full_px` (`11.0` cells) at `+24` frames with angular crystalline fracture veins, inner catalyst ripple, emerald plasma perimeter arcs, `GpuPost_Fx_Scene_Ring` refraction, 22 parabolic 3D arcing pressurized liquid-Tiberium splash streams (`GPU_CFX_CHEM_SPRAY`), 32 parabolic `GPU_CFX_SHARD` emerald crystal sprays, and six travelling green wavefront lights (zero dust wall or smoke puffs).
  5. Smoke-free 30-degree 3D volumetric raymarched Crystal Spire Cluster, Liquid-Ichor Splash Crown & Sarajevo Ion-Plasma Sky-Beacon (`2..222` frames, `GPU_CFX_LIQTIB` submode 3): 34-step isotropic 3D volumetric raymarcher (`LiqTib_Pillar_Field3D` + `LiqTib_Crystal_Cluster_Sdf3D`) featuring a 19-spire starburst cluster of tilted 3D hexagonal emerald Tiberium crystal monoliths jutting out of Ground Zero, a 3D hollow parabolic pressurized liquid-ichor fountain splash crown, an upward-tapering triple-helix Sarajevo ion-plasma sky-beacon & vertical aurora sheath, three razor-thin 3D foreshortened horizontal supersonic energy shock-halos, climbing emerald lightning arcs, and 4-point star crystal diffraction glints.
- Catalyst chain-reaction & fallout crystal seeding (`Regress_Bench_Tick`): sweeps ticks `0..24` out to `radius_cells * 256` leptons (`0` outside), shattering destroyed targets into bouncing Riparius `CRYSTAL1..4` shards, triggering sympathetic crystal bursts on existing Tiberium cells in the blast radius, and seeding new Riparius Tiberium crystals across bare cells inside `dist_ratio <= 0.66`.
- Tactical loaded-Harvester & Tiberium-Silo storage ruptures (`ShaderFX::Tiberium_Storage_Rupture`, `LiqTibFxMath::Evaluate_Storage_Rupture` in `code/liqtibfxmath.h`, called from `UnitClass::Explode` when `can_tib_explode` and from `BuildingClass::Do_Destruction` before `Storage` bails spill): borrows lightly from `GPU_CFX_LIQTIB` at tactical scale (`~1.3..3.1` cells, `~1.8..3.1 s` total vent life; zero effect on empty vehicles or empty silos, render-only with zero `SimCRC` impact). Color-matched to stored bails via fractional `p2` (`0.0` Riparius emerald .. `1.0` Cruentus sapphire/cyan, plus per-jet/per-shard species mixes on mixed silos and Blue Cruentus support in `GPU_CFX_CHEM_SPRAY`).
