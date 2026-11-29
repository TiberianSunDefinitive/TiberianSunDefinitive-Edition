# GPU architecture assessment: deferred G-buffer and Radiance Cascades (2026-11-15)

Request: "Look into whether Radiance Cascades and Isometric Deferred G-Buffer & Height
Reconstruction make sense for us." A study of the engine as it is today (GPU world view, bgfx on
Direct3D 12, native 3840 x 2160). Nothing here was built or run. Tags: [V] read in the code,
[E] estimate, [A] assumption, [W] from public descriptions (sources at the end).

Rules that frame both answers: the GPU only draws (no read-back into game logic, nothing that
feeds simulation, sync or saves); no shader touches the interface; nothing may show what shroud,
fog or cloak hide; approved looks do not change without the user's say.

## 0. What the GPU view is today (the baseline both ideas would change)

- World framebuffer: BGRA8 colour + D32F depth, the tactical view's size (33 MB each at 4K), plus
  an R32F "alpha/light" target of the same size for the game's own light levels (gputerrain.cpp
  Create_Render_Targets). [V]
- The colour written is not albedo. Every sprite and tile is drawn through the game's palette
  machinery: drawer tint, day/night level row, house remap, VPL shading for voxels. The colour in
  the world target is already the game's lit picture; every GPU light since then is added on top
  of it (screen blend on ground, gain on objects). [V gpusprite.cpp, fs_gpusprite.sc]
- Depth: terrain, structures, overlays and terrain objects write a "ground row" key
  (`0x8000 - ground row + bias`) stepped per image row or from a z-shape; units, infantry and
  aircraft write none. [V gpu_lighting.md 3.1, fs_gpusprite.sc]
- Light pass (fs_worldlight.sc): world position rebuilt from that key and a bias calibrated from
  48 terrain samples; per-pixel lights with a march against a 512 x 512 per-cell occluder height
  map for soft shadows; units are marked in the world alpha and lit per object from the CPU;
  voxel twins carry a per-pixel normal byte that only shapes the object gain; buildings get a
  side/height factor from screen column/row against their footprint (no normals); projected unit
  silhouettes as casters; HDR flash energy and bloom. [V]
- Special cases this produced: units without depth (alpha mark, per-object light, hidden-object
  second draw against world depth), building side/height guess, weathering by screen row on
  structures, depth bias calibration, projected caster silhouettes from the 8-bit atlas.
- Frame budget: roughly 12 to 16 ms a frame in the view (user's figure, not measured here).

## A. Isometric deferred G-buffer and height reconstruction

### A.1 What a G-buffer would hold here

| channel | format at 4K | who can fill it honestly |
|---|---|---|
| base colour (the game's lit colour, not albedo) | existing BGRA8 | everyone, as now |
| depth / height | existing D32F, or an R16 height above ground | terrain (exact: cell height + ramp), voxels (exact: real geometry), structures (ground row today; a proxy box could add height), infantry/trees/overlays (billboard: ground point + image row) |
| normal | RG8 octahedral (16.6 MB) or 2 bytes of an RGBA8 | terrain: yes, one normal per ramp type (the 20 TS slope shapes; no per-pixel bumps, tiles have no normal art); voxels: yes, per voxel (36 or 244 normals); structures: proxy only (see A.2); infantry, trees, overlays, Tiberium: no |
| material / flags | 1 byte | everyone: water, wet pavement, unit, structure, emissive, "no normal" |
| object id | 1 to 2 bytes | everyone at record time (useful for per-building fields, cloak groups, selection-free outlines) |
| emissive | 1 byte | TC32 sidecar art (E1 today), detected lamps; 8-bit art otherwise none |
| house-colour mask | 1 bit | palette 16..31 on paletted art, accent plane on TC32 |

A practical layout: one extra RGBA8 target, `(normal.x, normal.y, material|flags, emissive or
house bit)`, with depth staying in the D32F. That is 33 MB more at 4K and one MRT slot.

Why not separate true albedo and re-light everything: the palette system bakes the game's own
lighting (VPL voxel shading, tint and level rows, house remap) into the index before a colour
exists. Undoing it would mean re-implementing the classic look in the light pass and would change
every approved picture. The honest G-buffer for this engine is "lit base colour + geometry
channels", with GPU lights added on top as today.

### A.2 What can and cannot be reconstructed per producer

- Terrain: height exact (cell level x 104 leptons + ramp interpolation, already used by the
  occluder map); normal exact per ramp (flat, 4 single slopes, 4 corners up, 4 corners down,
  4 double slopes, 3 special); tile art has no normal detail, so cliffs drawn as flat tiles get the
  ramp normal of their cell, not the painted rock face. [V shapes, A cliff appearance]
- Voxels (vehicles, aircraft, voxel turrets, voxel animations): position and normal per voxel
  exact. With Part 2 of this round (docs/gpu_voxels.md) the GPU rasterises them and knows each
  pixel's voxel; depth and normal per pixel fall out. [V]
- SHP structures: the art is a painted picture. Known: foundation (cells), art Height=, ground
  row of every pixel (today's depth), screen column. Reconstructable: a proxy box (foundation x
  Height=), per pixel the face the camera sees first (left wall, right wall or roof) from the
  pixel's position against the box's projected edges; that gives a normal of three choices and a
  height. Stays a guess: domes, spires, towers, cooling stacks, overhangs, open pads, anything
  not box-shaped; where the art's roof line is below the box top, roof pixels are taken for wall.
  Today's side/height shading (gpu_lighting.md 16.4) is already a continuous version of this
  guess; a proxy normal would make it sharper, not truer.
- Infantry, trees, overlays, Tiberium, SHP vehicles, animations: billboards. Height from the
  image row above the ground point; normal "faces the camera" or none. Nothing better without
  new art (normal maps would be new art, excluded).
- Walls: per-piece boxes are fine geometrically; their art has a top, so a box works better
  than for buildings.

### A.3 What it would simplify or delete

| today's special case | with depth + normal channels |
|---|---|
| units write no depth, alpha mark, per-object light (voxels) | gone for voxel units: per-pixel light from their own depth and normal |
| per-object light for infantry and SHP vehicles | stays (or billboard depth + flat normal: a modest gain) |
| direction-aware object gain via the twin's normal byte | replaced by the real per-pixel normal |
| depth-bias calibration (48 samples, median) | gone if a height channel is written; otherwise unchanged |
| building side/height factor (screen column/row) | replaced by proxy-box normals: same idea, written once, read like any normal |
| weathering "faces up" guess on structures | proxy normal; voxels already use their normals |
| hidden-object second draw | stays: what is hidden is by definition not in the G-buffer; with unit depth it could become a cheaper depth-only test, not a removal |
| projected unit silhouettes for light shadows | stays (screen-space marching on the G-buffer cannot see the parts of the scene that are off-screen or behind) |
| water / pavement marks in world alpha | move to the material byte (frees the alpha) |

### A.4 Cost at 4K [E]

- Memory: +33 MB for one RGBA8 geometry target (or +17 MB for an RG8 normal alone). Depth and
  colour exist already. A separate R16 height: +17 MB (optional).
- Bandwidth: writing 4 more bytes per covered pixel and reading them once in the light pass:
  about 2 x 33 MB a frame, around 4 GB/s at 60 fps, well under 0.3 ms on the user's GPU. Overdraw
  of sprites multiplies the writes by the overdraw factor (2 to 3 in a base): 0.2 to 0.5 ms.
- Passes: none added. The world view already draws everything into one framebuffer; MRT adds an
  attachment, not a pass. The light pass reads one more texture per pixel.
- Against 12 to 16 ms: 2 to 4 percent. The per-object CPU work it removes for voxel units
  (gpu_lighting.md 5: up to 0.5 ms worst) roughly pays for it.

### A.5 Fit with bgfx on Direct3D 12

- MRT: bgfx allows up to 8 attachments (BGFX_CONFIG_MAX_FRAME_BUFFER_ATTACHMENTS), D3D12 8 RTVs;
  same size required, mixed formats allowed. [V bgfx, A config default]
- Blending: sprites use opaque, 25/50/75 translucency and darken. With MRT the geometry target
  must not be blended like colour: a translucent or darkening record must leave it alone. bgfx
  supports independent blend per attachment (`BGFX_STATE_BLEND_INDEPENDENT` + per-RT RGBA), or
  the geometry target can be written with colour-write masks only by opaque records. Shadows
  (darken records) must write nothing to it.
- Formats: RGBA8 and RG8 are framebuffer formats everywhere bgfx runs; D32F is already used and
  sampleable.
- Draw-call batching: the sprite pass splits batches by state; an MRT write mask per record kind
  adds at most a split between opaque and translucent records, which already exists.

### A.6 Translucents, the CPU overlay, the interface

- Translucent things (cloak refraction, particles, lasers, waves, weather, haze, HDR flashes)
  stay forward, after the light pass, exactly where they are; they write no geometry.
- The keyed CPU overlay (text, markers, lines) and the interface sprite layer are composited
  after everything and never read or write the G-buffer. Nothing changes for them; no shader
  reaches the GUI.
- Shroud and fog: the soft shroud is drawn after lighting as now. The G-buffer holds only what
  was drawn, and the draw loop already leaves out what the player may not see, so it cannot
  reveal anything. Object ids must not be written for hidden objects (they are not drawn).

### A.7 Migration, each step leaving a working game

1. Add the geometry target as a second colour attachment of the world framebuffer, cleared to
   "unknown". Nobody writes it yet; the light pass ignores it. (No picture change.)
2. Terrain writes its ramp normal and material (water, pavement). The light pass uses the normal
   for N.L on ground only where known; a flat tile gives (0,0,1), which reproduces today's look
   on flat ground exactly. Water and pavement marks move from world alpha to the material byte.
3. GPU voxels (this round's Part 2) write depth, normal, material "unit". The light pass lights
   them per pixel; per-object gain and alpha mark retired for them only.
4. Structures: proxy-box normals written at record time from the footprint; the side/height
   factor in the light pass is replaced by N.L on those normals. Needs the user's look check:
   it changes how lit buildings look.
5. Optional: height channel instead of the depth-bias calibration.
6. Infantry and SHP units keep per-object light (or a billboard normal later).

### A.8 Recommendation: adopt partially

- Adopt: one geometry target (normal + material byte + emissive/house bit), producers terrain and
  voxels; depth as it is; material byte replacing the alpha marks.
- Do not adopt: albedo separation (would re-light the approved palette look), per-pixel object
  ids beyond a cheap byte, normals for SHP art beyond the proxy box.
- Defer: proxy-box normals for structures until the user has seen voxels lit per pixel; it is a
  look change on every building at night.
- Reasons: the honest producers are exactly terrain and voxels; they are also where the current
  workarounds are densest (units without depth, alpha mark, per-object light, calibration).
  Cost is small (about 33 MB, under half a millisecond). Everything SHP stays a guess whatever
  container it is stored in.

### A.9 Plain-language verdict (G-buffer)

Worth doing in part. Add one extra screen-sized layer that stores which way each pixel faces and
what it is made of, filled by the ground and by vehicles (the only things whose shape the game
really knows). Lights then fall on vehicles and slopes correctly, and several workarounds go
away. Buildings, infantry and trees stay painted pictures: a G-buffer cannot know their shape
without new art, so their lighting stays an educated guess. Costs about 33 MB of video memory
and well under a millisecond.

Decisions that are yours:
1. Go ahead with the partial G-buffer (terrain + vehicles) after Part 2's GPU voxels are seen
   on screen?
2. Should buildings get box-shaped normals at night (sharper side lighting, wrong on round
   buildings), or keep today's softer side/height shading?
3. Is it acceptable that a lit vehicle looks a little different from today once it is lit per
   pixel (unlit vehicles stay identical)?

## B. Radiance Cascades

### B.1 What it is [W]

Radiance Cascades (Alexander Sannikov, Grinding Gear Games) store a radiance field as a stack of
probe grids ("cascades"): near intervals at fine spatial and coarse angular resolution, far
intervals at coarse spatial and fine angular resolution, the observation being that resolving
light near an object needs spatial detail and far away needs angular detail. Each cascade is
ray-marched over a short interval of a scene field (in 2D: an emissive colour texture plus a
distance field of occluders), then merged from the coarsest down, each level bilinearly blending
the one above. The field is rebuilt every frame; the cost depends on resolution and cascade
count, not on the number of lights. Published figures: Sannikov reports a constant ~12 ms for his
scene with 2, 102 or 1002 emitters; a hobby 2D demo runs at 0.3 ms on a GTX 970; the holographic
variant reports 1.85 ms at 512 x 512 and 7.67 ms at 1024 x 1024 on a laptop RTX 3080.

### B.2 What it would buy over the current light pass

- Soft shadows from every light and emitter, with physically shaped penumbrae: today there are
  soft shadows already (smoothstep band widening with distance, marched against the cell height
  map) for structure lights, headlights, pools and flashes. Gain: shadows from emitters that do
  not cast today (Tiberium, lasers, fire), and penumbrae from area sources. Moderate.
- One bounce of light off surfaces: in this art the surfaces are dark at night and the palette
  already paints ambient; a bounce would show mostly as coloured spill (red from a burning
  building, green from Tiberium) onto nearby ground and walls. Moderate to small at RTS zoom.
- Emissive Tiberium, fire and lasers lighting their surroundings at no per-light cost: Tiberium
  already gives point lights per 3x3 patch, flashes and lasers are FLASH lights. The cost of the
  current per-light approach is bounded by tile binning (well under a millisecond at night). The
  "no per-light cost" argument matters little here.
- Sky / ambient occlusion in tight bases: real benefit, darkening alleys between buildings and the
  foot of cliffs. But a height-map ambient occlusion pass on the existing 512 x 512 occluder map
  does most of that for far less.

### B.3 What it needs as input, and what this game can supply

- Emitters: a texture of emitted light. Supplyable: the light list (positions, colours, reach),
  Tiberium patches, flashes, TC32 emissive masks, lamp flares, burning animations by type. Would
  be rasterised into the field each frame.
- Occluders: a 2D occupancy or distance field. Supplyable: the per-cell occluder height map
  (ground height + structure Height=), the world depth target, the cell map. Units are thin and
  not in the map.
- The catch: occlusion here is 2.5D. A 2D cascade field treats every occluder as an infinitely
  tall wall in the plane. A one-level wall would block a light on a 600-lepton tower as fully as
  a 3-level cliff blocks a lamp on the ground. The existing march compares heights along the ray;
  2D cascades cannot without becoming a 2.5D or 3D method (height-field cascades are research,
  cost grows with the angular dimension).

### B.4 The honest problems

1. Projection: in screen space the iso picture is not a plan; a building's facade covers ground
   behind it, so screen-space cascades would light "through" or "onto" the wrong things. A
   ground-plane (map-anchored) field avoids that but then lights facades only at their foot.
2. Height: as B.3; light leaking over or through low occluders, or wrongly blocked by them.
3. Thin occluders: coarse cascades leak through one-cell walls and thin units; fixes (bilinear
   fix, more probes) cost resolution. [W general; not tested here]
4. Cost at 4K: a screen-resolution field is 8.3 M probes at cascade 0; at quarter resolution
   (960 x 540) and 5 to 6 cascades: estimated 1.5 to 3 ms on the user's GPU [E, scaled from the
   published 1024 x 1024 figures], i.e. 10 to 20 percent of today's frame.
5. Temporal stability: screen-anchored probes shimmer while scrolling; a map-anchored grid is
   stable but must be re-centred and clipped to the view; units moving cell to cell change the
   field in steps unless splatted continuously.
6. Interaction with what exists: direct lights, shadows, HDR energy and bloom would have to be
   either replaced (losing approved looks: tower pools, headlight beams, lamp flares) or kept,
   with cascades adding only indirect light, which must then not double-count. The weather grade
   (night tint, clouds) must apply after, as it does to the WORLD list today.
7. Hidden information: the field must be built only from what the player may see (no emitter or
   occluder under shroud or fog, none from cloaked or hidden objects), as the light gather does
   now. Doable, but the field spreads light, so an emitter at the edge of fog must be cut before
   it lights visible ground beyond (same rule as the current lights' reach).

### B.5 A reduced form

Cascades on a map-anchored ground-plane field at about 4 texels per cell, covering the view plus
a margin, for ambient occlusion and one coloured bounce only; direct lights, shadows, HDR and
bloom kept exactly as they are. Inputs: occluder heights as a soft 2D occupancy (height mapped to
opacity, so low things block less), emitters from the existing light list. Output: an indirect
term added under the WORLD list, objects sampling it at their foot. Estimated 0.8 to 1.5 ms at
4K [E], 2 to 3 weeks of engineering [E] including tuning, with the leaking and height caveats
of B.4 still visible as faint light where it should not be.

Cheaper alternative with most of the visible gain: height-map ambient occlusion (horizon-based,
a few taps per pixel on the 512 x 512 occluder map) for the "tight base" darkening, plus coloured
spill as wide, low-intensity point lights from fires and large Tiberium fields through the
existing light list. Estimated 0.2 to 0.4 ms, a few days [E].

### B.6 Recommendation: not for this game now; prototype only if the cheap alternative falls short

- The direct lighting it would replace is already per-pixel, shadowed and binned, and cheap.
- Its main strength (many emitters, no per-light cost) is not this game's bottleneck.
- Its main weakness (flat 2D occlusion) hits exactly what this game has: cliffs, multi-level
  terrain, tall and short buildings, thin units.
- The visible gain (bounce and occlusion) is reachable by height-map AO and a few spill lights
  for a tenth of the cost.

### B.7 Plain-language verdict (Radiance Cascades)

Not worth it for Tiberian Sun right now. It is a clever way to light flat 2D worlds with many
glowing things, but this map has height everywhere (cliffs, walls, tall and short buildings), and
the technique sees the world as flat, so light would leak over or be blocked by the wrong things.
The lights we have already cast soft shadows. If the darker nooks between buildings and coloured
glow spilling from fires are what you want, a simpler "ambient occlusion" pass gets most of it at
a fraction of the cost.

Decisions that are yours:
1. Do you want ambient darkening in tight bases and at cliff feet (the cheap height-map AO)?
2. Do you want coloured light spill from fires and Tiberium fields (a few wide, soft lights)?
3. Should a Radiance Cascades prototype (ground-plane, indirect only, 2 to 3 weeks, 1 to 1.5 ms)
   be tried anyway, knowing the height problem?

## Sources

- 80.lv, "Radiance Cascades: New Approach to Calculating Global Illumination":
  https://80.lv/articles/radiance-cascades-new-approach-to-calculating-global-illumination
- Freeman, Sannikov et al., "Holographic Radiance Cascades for 2D Global Illumination", arXiv
  2505.02041: https://arxiv.org/abs/2505.02041
- Osborne, Sannikov, "Radiance Cascades: A Novel High-Resolution Formal Solution for
  Multidimensional Non-LTE Radiative Transfer", arXiv 2408.14425: https://arxiv.org/abs/2408.14425
- T. Legoc, "Radiance cascade" (implementation notes, 2D, SDF + colour input, per-cascade
  dispatch, sequential merge): https://tlegoc.github.io/blogs/radiance-cascade
- Engine facts: gputerrain.cpp (targets), fs_gpusprite.sc, fs_worldlight.sc, gpu_lighting.md,
  gpu_hidden_objects.md, true_32bit_colour.md, bgfx sources in thirdparty/bgfx.cmake.
