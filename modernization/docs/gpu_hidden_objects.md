# GPU world view: show hidden objects (2026-11-15; built, never run)

Request: "Vehicles and infantry occluded by game assets can be highlighted with a non-overbearing sort of shape overlay (this should be a game toggle - show hidden objects)? This should also work (but be rendered a bit differently) for subterranean units moving under the gameplay area (seen under detection or from friendly units)."

GPU world view frames only (`GpuSprite_Skip_Cpu`: view on, not a compare frame). View off, compare and parity frames: nothing. Render-only: reads the game while the frame is recorded, changes nothing, no simulation random numbers, no read-back. Nobody has seen it on screen; every value is a first guess to tune.

## 1. The toggle

Options > Video > Quality, last row "Show hidden objects", under "Sun shading" (shellsetup.cpp `OS_HIDDEN_OBJECTS`; the chip says "GPU VIEW ONLY" while the GPU world view is off). Stored in SUN.INI `[Video] ShowHiddenObjects`, default on (options.cpp/.h `OptionsClass::ShowHiddenObjects`). It is a local display setting: never written to saves, never part of multiplayer sync (it is read only by tactical.cpp's drawing). Like every other option it is inside the `OptionsClass` block that game recordings copy raw (init.cpp `Save_Recording_Values`), which changes nothing in play.

Reachability: the v2 options screen is reached only from the main menu (mainopt.cpp `Main_Options_Dialog`, "the options entry on the main menu is the only caller"). The in-game menu's SETTINGS (shelldialogs.cpp `GM_SETTINGS`) opens the game controls dialog (`GameControlsClass`), which has no video rows. So the toggle cannot be changed during a match; it takes effect from the next frame drawn after leaving the options screen. No hotkey was added.

## 2. Units covered by something drawn in front of them

**Who.** Vehicles (`RTTI_UNIT`) and infantry (`RTTI_INFANTRY`) that the draw has already let through (`Tactical::Draw_Objects`: not fogged, enemies not shrouded, not `VISUAL_HIDDEN`), and in addition (tactical.cpp `Hidden_Outline_Begin`):
- seen normally: `Cloak == UNCLOAKED` and `Visual_Character() == VISUAL_NORMAL` (no cloak in any stage, no ripple), type not `IsInvisible`;
- its cell neither shrouded nor fogged (`Map.Is_Shrouded`, `Map.Is_Fogged`), for every house, since the overlay is drawn above the shroud layer;
- something near could cover it (`Hidden_Cover_Near`): a structure, a terrain object (tree, rock) or a bridge in a cell in front of it (cells with dx, dy in -1..3 and dx + dy in 1..4, i.e. up to four cells toward the bottom of the screen and one to either side), a cell there higher than the unit's own, or a bridge over the unit's cell. This is only a gate, so a unit in the open costs nothing; the world depth decides per pixel.

Aircraft are left out (in flight they are drawn above everything; landed ones are rare and small).

**How "covered" is known per pixel.** The world pass draws each unit with a depth test against the world depth buffer (`z < buffer`; units write no depth). Terrain tiles (cliffs and high ground included), structures and every other image drawn with z-write (bridges, walls, z-writing terrain objects) are in that buffer. While a unit is drawn, `GpuSprite_Set_Hidden_Outline` tags its records (gpusprite.cpp `New_Record`); at the bake each tagged, drawn record that is not a darkened shadow is kept a second time (`Emit_Hidden_Outline`), and the copies are drawn first in the interface layer (`Emit_Hidden_Overlay`, a batch right after the interface separator) with the sprite program in overlay mode. The fragment shader (fs_gpusprite.sc, overlay kind 0) takes the record's own image coverage (8-bit atlas, TC32 page or true-colour voxel page, whichever the world pass used) and the record's own depth exactly as the world pass computed it (the stepped rows or the z-shape), reads the world depth there (`s_worldDepth`, bound only for this batch, after the object view has finished with it), and draws only where the unit is behind it by more than `DEPTH_MARGIN`: the pixels the world pass hid. Visible parts stay as they are.

GPU voxel vehicles write per-pixel depth (gpu_voxels.md section 10), so they count as cover: a unit the gate lets through that stands behind one is outlined where the vehicle hides it. Their own overlay copy uses the same per-pixel depth as their world pass (`Sprite_Depth`), so a vehicle never outlines itself.

What does not count as cover: anything drawn without z-write. Other units that write no depth (CPU-drawn vehicles), infantry, aircraft, animations, particles, smoke, the weather and any terrain object or overlay drawn without z-write. Trees and other terrain objects: `TerrainClass::Draw_It` (terrain.cpp) draws a still one with z-write, so it counts as cover; one that is animating (falling, crumbling, swaying art) is drawn without z-write and hides a unit in the picture without an outline.

**Look.** In the unit's house colour (`HouseClass::RemapColorRGB`) times `BRIGHT`, rendered as F2 3D clay relief: a translucent directional-shaded fill (`FILL`) lit from above-left using GPU voxel normals (`s_voxTc.a`) with shade-derived crevice AO, baked SHP unit/infantry normals and AO (`s_spriteMat`), or a coverage-dome fallback weighted by unlit sprite luminance on unbaked frames. Silhouette edges (`ring1`) take a crisp 1-pixel rim (`OUTLINE`) and a 1-pixel dark outer contrast halo (`HALO`, quad expanded by 1 px in `Emit_Hidden_Outline`) so light and dark factions remain legible over bright snow and shadowed steel. Premultiplied into the interface layer, so it is not graded, bloomed, shadowed, distorted or weathered, and every interface record (health bars, selection boxes, pips, text, order lines) is drawn over it. The covered amount fades in over `DEPTH_RAMP` z units behind the margin, so a unit's lowest rows touching the ground in front of it do not flicker on and off.

**Fade.** Per unit, on the game-frame clock (`Gpu_Water_Clock`: game frames carried between ticks by the render interpolation, still while paused): the overlay fades in over `FADE_FRAMES` when the unit comes near cover and out when it leaves (tactical.cpp `Hidden_Fade_Step`, a small table keyed by object, pruned when objects stop being drawn). A cloak, the shroud, the fog or the toggle ends it at once, with no fade-out that could hint at anything.

## 3. Units travelling underground

**What the game does.** A subterranean unit (any unit whose locomotor is `TunnelLocomotionClass`: the subterranean APC, the devil's tongue, and any other `Locomotor=` tunnel unit in the rules) is in `LAYER_UNDERGROUND` while `STATE_TUNNELING` (tunnel.cpp `In_Which_Layer`). Its drawn form is `VISUAL_RIPPLE` (tunnel.cpp `Visual_Character(false)`), its targeting form `VISUAL_HIDDEN` (raw). Its height is below ground, so the CPU's depth test puts the ground in front of it: its body is not seen by anyone, the owner included. What the CPU path does show (techno.cpp `TechnoClass::Draw_Post_Render`): the owner's selection box (black while below ground) and health bar when selected; to any player whose sensor covers its cell and while it is deeper than 20 leptons (`HeightAGL < -20 && cell->Is_Sensed(PlayerPtr->HeapID)`), its box and health bar without being selected. The radar shows a sensed one as DETECTED_SUBTERRANEAN with EVA "subterranean unit detected" (`TechnoClass::Is_Radar_Visible`, `TechnoClass::Update_Radar_Position`).

**GPU view.** The body of a unit in `LAYER_UNDERGROUND` is not recorded at all (tactical.cpp `Draw_Objects`, `gpu_underground`): no image, light, light shadow, weathering or stealth tag. The decorations are drawn exactly as before. The ground mark is drawn (`Hidden_Ground_Mark`) when:
- the option is on, and
- the unit is the player's own or an ally's, or the player sees everything (`Is_Cloak_Visible_To_Local_Player`: owner, player control, ally, ObiWan, Debug_Map), or it is another house's unit with `HeightAGL < -20` under a cell the player senses (the `Draw_Post_Render` test above), and
- it passed the draw loop (not fogged, an enemy not shrouded, not `VISUAL_HIDDEN`), and its cell is neither shrouded nor fogged.
The moment the sensor stops covering it (array destroyed or unpowered, the unit leaves the field) the mark is gone in the same frame, with no fade-out. Entitled again: it fades in over `FADE_FRAMES`.

**Selecting a buried unit.** Because the body is skipped, `Draw_It` never runs and the unit would never enter `SelectableObjects`. `Draw_Objects` therefore registers it itself (`Add_To_Selectables`) at its ground point (`Hidden_Ground_Pixel`, the point under the ground mark) for own and allied units (`Is_Cloak_Visible_To_Local_Player`), whether or not the hidden-object option is on. Click and band select then work as for surface units (a band takes only the player's own units; allies give single-click info). Enemy units are never registered, sensed or not. Orders use the normal path.

**Look (fs_gpusprite.sc, overlay kind 1).** At the unit's drawn position projected to the ground (`Map.Get_Height_GL`), in its house colour times `BRIGHT`: a dashed ellipse `MARK_RX` pixels across half (half as high, the iso ground ratio), `DASHES` dashes turning slowly, pulsing gently; inside it soft ripple rings moving outward and a faint fill, like disturbed earth over the moving unit. It cannot be taken for the covered-unit outline (no unit shape, dashed, at ground level, moving rings). Interface layer as above, under every interface record. Every motion period divides 64 game frames (dashes 16, pulse 16, rings 8), so wrapping the clock is never seen.

### 3.1 Units riding a map tunnel (b30-tunnels)

A map tunnel is a `TubeClass` path between two mouth cells; a vehicle or soldier on it has `CurrentTube >= 0`, is lifted off the cell lists (`Mark(MARK_UP)`, not `IsDown`) and stays in the ground layer, moving along a straight line in height between the two mouths. It is not `LAYER_UNDERGROUND` (that is the tunneller's), so none of section 3 applied to it. Nothing in the tube casts sight (`Look` runs only in `Per_Cell_Process`, which `UnitClass::AI` skips while `CurrentTube >= 0`), and its `HeightAGL` stays 0.

What the original game shows: no body at all. `UnitClass::Draw_It` draws the hull only when `CurrentTube == TUBE_NONE`, and `InfantryClass::Draw_It` draws the soldier only when `CurrentTube == -1`; for a rider both only register it for hover and click (`Add_To_Selectables`) at its point on the height line. So the unit vanishes the moment it enters the tube, for every player. The box and bar are drawn when it is selected (or hovered); the box and bar for a sensed unit below the ground (`TechnoClass::Draw_Post_Render`) need `HeightAGL < -20`, which a tube rider never has, so a sensor array reveals nothing of an enemy in a tunnel.

This is why the x-ray stopped at the mouth: the covered-unit outline is a copy of the records the body draw makes, and inside the tube no records were made. The outline showed while the unit drove into the mouth arch and ended when `CurrentTube` was set.

Rule (tactical.cpp `Hidden_In_Tube`, `Hidden_Tube_Visible`): the player's own and allied units (and everything for an observer or `Debug_Map`) in a tunnel get the covered-unit outline for the whole run, at any ground state above them:
- The body is drawn while the outline is open (`GpuSprite_Hidden_Outline_Open`, tested in both `Draw_It`s), so the outline has records to copy. The world depth test hides the body under the hill and the outline shows it there. A part of the body that is not under cover (inside the mouth arch, or where the height line runs above the ground) is drawn normally. Its voxel shadow and hover cushion are not drawn (unit.cpp `Unit_Draw_Voxel`).
- The cover gate is bypassed (the hill over the unit is the cover; the gate looks for higher cells in front and finds none once the unit is under flat or high ground).
- The shroud and fog test on the cell above is bypassed (no sight is cast from inside the tube, so the outline and, with fog of war on, the whole unit were dropped as soon as the unit left the sight it had at the mouth).

With "Show hidden objects" off, or for an enemy rider, the body is not drawn, as in the original. An enemy unit in a tunnel gets no outline, no box and no bar, sensed or not (stricter than the original only in withholding the box and bar of a hovered or selected enemy rider, which also keeps the Accessibility "every health bar" row from tracing it); it still registers for hover and click as in the original. Selection brackets and the health bar of a friendly tunnel rider follow the unit through the fog-skip bypass. Fade, option toggle (`ShowHiddenObjects`) and look are those of section 2. Classic CPU view, compare and parity frames: unchanged (the outline is never open there).

A tunnel rider also casts nothing onto the ground above it: no light-cast shadow (`Gpu_Light_Object`), no headlight or tail-light pool, no voxel shadow or hover cushion (`unit.cpp`), no snow prints, slime marks or dust (`ShaderFX::Track_Units`, `Track_Feet`; see gpu_combat_effects.md), and no damage smoke, fire, embers or heat shimmer when it is badly hurt (combatfx.cpp `Fx_Damage_Emitters`, shaderfx.cpp `Draw_Burning`), which would otherwise drift over the hill and give away an enemy in the tunnel. Weather grit and puffs already skip it (ion.cpp needs `IsDown`, and a rider is lifted). Marks resume at the exit mouth.

## 4. Values (gpusprite.h `GpuHiddenLook`, the only place they are set)

| Value | Chosen | Meaning |
|---|---|---|
| FILL | 0.52 | 3D clay relief fill alpha on covered pixels |
| OUTLINE | 0.86 | crisp 1-pixel silhouette rim alpha |
| HALO | 0.48 | 1-pixel dark outer contrast halo alpha |
| BRIGHT | 1.00 | house colour scale (modulated by directional light and AO) |
| DEPTH_MARGIN | 6 | z units the unit must be behind the world depth |
| DEPTH_RAMP | 10 | z units over which the covered part fades in |
| RING | 0.55 | ground mark dashed ellipse alpha |
| RING_PX | 1.5 | ellipse half thickness, pixels |
| DASHES | 12 | dashes round the ellipse |
| RIPPLE | 0.16 | ripple ring alpha |
| MARK_FILL | 0.06 | faint fill inside the ellipse |
| MARK_EXTENT | 1.25 | quad half size per ellipse radius |
| MARK_RX | 26 | ellipse half width, pixels (a cell is 48 wide) |
| FADE_FRAMES | 6 | fade in/out, game frames |

## 5. Cost (estimates)

Nothing when no unit stands near cover and no entitled unit is underground: no tag, no copy, no batch, the depth is not bound. Per unit near cover: about 20 cell reads on the CPU, one extra quad, and per pixel of its image about 10 texture reads (coverage, parameters, depth, 8 outline taps), most pixels ending after the first three (not covered: discarded). 50 units near cover at about 3000 pixels each: about 1.5 M pixel shader runs, estimated well under 0.1 ms at 4K. Ground marks: one quad of about 65 x 33 pixels each, negligible.

## 6. Limits and what can only be judged on screen

- Cover only by what writes depth (section 2). A unit behind smoke, an animation or a unit that writes no depth is not outlined; behind a GPU voxel vehicle it is (when the gate is open).
- The cover gate looks at cells in front; a very tall structure more than four cells in front could hide a unit's top without the gate opening (no outline then).
- The depth margin and ramp are guesses in the world pass's z units; too small shows speckles at the unit's feet on slopes, too large hides thin cover. Needs a look on screen.
- A unit drawn through a factory door (`BuildingClass::Draw_It`) is drawn outside the draw loop and gets no outline.
- Outline thickness is in image pixels (1 to 2 pixels at native 4K); whether that reads well at 4K is for the eye.
- Allied units under shroud get no overlay even though the player knows of them (the overlay is drawn above the shroud layer, so it is kept off shroud and fog for everyone).
- Underground marks use a fixed size for every unit type.
- Not changed: sensors do not make a cloaked enemy drawn on the battlefield (see gpu_water_stealth.md 2.2); this overlay does not outline cloaked units of any house.
