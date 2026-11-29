## Second pass (this version): what changed after the art review

The review found black slabs and mud specks under the original-based cameos, wrong or incomplete voxel subjects, three different looks and clipped subjects. What was done, and what could not be:

**1. New cut-out for the original-based route (`cutout.py`, replaces the colour classifier `origmask.subject_region`).** The old studio is not one picture but a few variants (clustering the border pixels of all 97 originals gives a 58-cameo mud-floor set, a 10-cameo green-grid set, an infantry floor, a sky set and singletons). The backdrop of each variant is estimated per pixel as the densest colour cluster over its members (mode, refined by an EM pass that ignores subject pixels); pixels within a small delta of it are background. Where most members' subjects cover the pixel (the middle of the frame) the estimate is unreliable and the old colour rules decide. Grid cameos use the exact lattice palette, so the solid green missile body of CHEM survives and thin lattice lines go. Then: components under 12 px removed, closing, hole fill (so dark parts inside the outline stay), mud that clings to the lower boundary peeled, flat slivers on the border dropped. Results: the black slabs of PODS, DETN and IONC are gone, RAD1-3 / TURB keep their whole building, base and arrow, CHEM keeps its body, PAVE lost the dark "legs". DETN's reticle is redrawn as a clean vector overlay (ring, ticks, crosshair, red sector) over the cut-out droid. Mud specks are gone from nearly all; some small flecks remain on a few (below).

**2. Voxel fixes (`fullset_vox.py`).** 6x supersampling; one post-process for every cameo (below); framing clamp that shrinks and re-centres until the subject keeps a 6 px margin on every side (HMEC, HOVR, CYCL, MWAR, WEED, SAPC no longer clip). Harpy: APACHE.VXL has a single section and the voxel library has no rotor model, so a rotor is drawn procedurally (translucent disc, motion-blurred blades, hub) at the mast. Hover MLRS: near-black palette indices are lifted to a metal floor; the game voxel's launchers really are two upright tubes, so the red-lit pods of the cameo cannot be shown (graded weak). Mobile Stealth Generator: Nod charcoal ramp and a blue emissive dome overlay. Stealth Tank: lower elevation (27 degrees) and cyan emissive dots at the wing tips. Orca Bomber: the cockpit-glass violet is mapped to a dark blue-grey. Nod greys are scaled to charcoal for every Nod voxel.
Where the game voxel is the wrong subject (Mobile EMP: a different vehicle; Mobile Sensor Array: folded crane without the mast; Devil's Tongue: a plain slab) the original cut-out is used instead (this needs the cut-out above; for Mobile EMP the black tracks match the old wall, so the cut-out is the convex hull of the solid parts).

**3. One family look (`post.py`).** Every cameo, whatever the method, goes through the same finishing pass: sprite edges are defringed (edge colour taken from the solid interior, alpha eroded half a pixel), a 1-px dark outline at 35 percent, an unsharp mask (radius 1.2, amount 0.6) restricted to the subject and a 3-px halo, contact shadow. The GDI house colour is one ramp (engine hue 29 = about 41 degrees, saturation 178, value 232) applied to voxels and sprites alike; Nod is one dark-red ramp. This removes the lemon/orange/ochre spread.

**4. Sprite structures** now fill about 92 percent of the frame width (they were 55-70 percent): crop to the opaque bounding box, scale to fit, no cap at the Scale2x passes. The Silo's brown dome is re-tinted blue-grey by colour class (it is not a remap colour, the brown is the sprite's own palette). Light Tower cameos (SPOT, NSPT) get the searchlight cone the originals show (warm for GDI, red for Nod).

**5. Sandbags** are rendered procedurally: two courses of rounded pillow bags as a lit, ambient-occluded height field with tied ends, tan colours from the original. The original cut-out cannot separate them from the floor (same colours); the procedural version reads clearly but is a clean stand-in, not the cameo drawing.

**6. Themes.** PULSICON moved to the neutral theme to match EMPICON. Nod backdrops: crack seams -40 percent, horizon red glow -30 percent, the light pool behind the subject is a neutral dark grey so red trims separate, sky hex band under 15 percent.

**Review item not followed: "use the game sprite for every subject that has one".** For infantry, walkers, walls, fences, EMP, SAM, laser turret, Titan, Temple, Refinery, Hand of Nod the sprite candidates were built and compared again (`_cand\<NAME>_spr.png` beside `_alt.png`). The sprites are 15-30 px figures in another pose, legs without guns, bare bases without their voxel turrets or different angles; at 8-12x they are far worse than the close-up cameo and break the user's standing directive (angle and zoom must match the original). Those stay original-based, now through the same scaler, cut-out and finishing pass as the other methods. Portraits and super-weapon icons have no game art at all.

**Not fixable without art the game does not have:** the Hover MLRS pods, the Mobile Sensor Array mast as a model, the Banshee's swept wing and the Repair Vehicle's arm as voxels (all absent from the voxel files); fine detail on any voxel (1,900-9,000 voxels per model). These are called out per cameo below.

## How the set was made (unchanged parts)

**Backdrops** (`themes.py`, shown alone in `backdrops.png`): three procedural themes, each with a ground variant (units, structures, infantry, super weapons, upgrades) and a sky variant (aircraft), same framing rules everywhere (horizon at 52 percent, soft light pool behind the subject, 0.22 vignette, low contrast, floor brighter toward the viewer).
GDI: steel-blue hangar wall with panel seams and a golden rim light, plated parade-ground floor with amber lane lines. Nod: dark basalt, red glow from behind/below, cracked floor with dim red seams, very faint hex lattice and scan lines. Forgotten / neutral: weathered concrete, Tiberium green haze, crystal spurs, cracks seeping green.
Theme assignment: GDI items = GDI; Nod items = Nod; items shared by both sides (Harvester, MCV, Mobile Sensor Array, Light Infantry, Engineer, Silo, Pavement, Sandbags, Light Post, Refinery, EMP Cannon and E.M. Pulse, Mutants, Hunter-Seeker) = Forgotten / neutral (`proof_other.png`). Super weapons and upgrades use the theme of the side they belong to.

**Voxel subjects** (`vox_render.py`, smoothed mode, 6x supersampled, box-downsampled to 256x192): pose = heading and elevation per cameo (ground default heading 208, elevation 42; aircraft 215/24; overrides in `fullset_vox.py`), framed from the original's subject box (derived with `origmask.target_box`). Multi-part models: hull + turret + barrel are separate parts with the art.ini `TurretOffset`; HMEC is 13 sections from HVA frame 0.

**Sprite subjects** (`fullset_spr.py`, `sprset.py`): the building's SHP frame 0, composed with its bib slab and `ActiveAnim` overlays, house colour re-applied from the mask, shadow frame as the cast shadow; Scale2x passes then sharp-bilinear to the exact size.

## Honest assessment

- The set is consistent and fully ours, but voxel renders are **not** richer than the cameos they replace: the cameos were pre-rendered from detailed models, the game's voxels are coarse.
- The original-based cameos keep the old pixel-art look at 4x (sharp, not more detailed); with the new cut-out they are clean, but a few dark parts that match the old black wall are partly lost (TWR1 gun barrels, JUGG/MMCH leg tips) and the three tower-upgrade pads still carry small floor-coloured flecks.
- Grades are stricter than the first version: any cameo with leftover old-backdrop pixels, missing subject parts, or a different subject than the original is not "good".
- Nothing was installed into the game. To use the set the user must approve it first.

## Reproduce
```
cd C:\Westwood\SUN\modernization\tools\graphics\cameo_render
py -3 -I fetch_missing.py        # REPAIR.VXL, M_EMP.HVA, OBLIICON.SHP from the MIX index (read-only)
py -3 -I make_full_set.py cand   # all candidates into full_set\_cand (about 5 min, voxels take about 11 s each)
py -3 -I make_choices.py         # method / grade / reason table -> choices.json
py -3 -I make_full_set.py final  # <SHPNAME>.png, proof sheets, backdrops.png, this README
```
Needs numpy and Pillow. Subfolders `_cand` (all candidate renders) and `_src` (recovered files and the backdrop cache `bgcache.npz`) are working data.
