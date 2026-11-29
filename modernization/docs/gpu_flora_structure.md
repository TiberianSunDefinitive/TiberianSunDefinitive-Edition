# Flora shader structure (light-1202; built and tested, never run in game)

Presentation only, GPU world view only. Nothing here touches the simulation, saves or sync.

## What was wrong

Every effect on a tree or plant treated its sprite as one flat card:

* Sway (`fs_gpusprite.sc` `Fx_Source` kind 1 for trees, `Fx_Flora_Source` kind 13 for Tiberium plants) sheared each row by one height formula: `((rows above the image bottom - 6) / 40) ^ 1.5`, the same for every sprite. The trunk of a tree whose crown starts 60 percent up still bent from row 6, the crown moved as one block, a sprite drawn with empty rows under its foot moved its foot, and a wide bush moved like a thin pole.
* Material maps (`STRUCT`/`OBJECTS.MATP`, baked by `matbake.py` from `infer_normals.py`): the normal was a box-blurred silhouette dome, so a tree was one pillow. Trunk and crown shaded as one lump in the sun and under lamps, the rim of every gap between branches tilted outward like the rim of the whole sprite, and the AO darkened cavities the dome invented (docs/gpu_material_maps.md section 1: "trees become rounded blobs").
* The Tiberium crystal pulse (`Fx_Flora_Colour`) rose from the image bottom, so it started under the plant's foot.

## What it does now

One rule reads the structure of each sprite frame from its own art: `code/florastruct.h` `Flora_Analyse` (the same algorithm in Python: `tools/matbake/florastruct.py`; keep them equal). From the opaque silhouette it finds
the foot (the lowest opaque row), the trunk axis and width (rows 5 to 22 percent of the plant's height above the foot, median width), where the crown starts (the first row, going up, wider than 2.2 trunk widths and 6 px more than the trunk for two rows), the crown's reach from the axis, and the top. A plant wide from the foot (a bush, a Fona blob; at least 12 px wide and the foot row over 60 percent of the widest row) is all crown. A sprite with no wide row (a dead tree, bare branches) takes the split 45 percent of the way up.

Sway: `spritefx.cpp` `SpriteFx_Flora_Structure` caches the structure per shape frame; `gpusprite.cpp` `Emit_Fx` packs it into the free `z` and `w` slots of the sprite record's seventh parameter texel (`Flora_Pack`, each value exact in a float). `Fx_Flora_Bend` in the shader replaces the height formula, keeping its strength at the top (so the largest movement is what it was):

* the foot and the lower 40 percent of the trunk do not move; the trunk head takes at most 10 percent of the top movement;
* the crown grows from there to the full movement at its top (exponent 1.35);
* across the crown the outer branches move 1.3 times and the middle 0.7 times, by distance from the trunk axis;
* rows below the foot (empty canvas) never move; transparent pixels stay transparent, because the shear only moves where the image is read.

A sprite with no readable structure (under 8 opaque rows) keeps the old formula. The Tiberium plants (kind 13) use the same profile at their own strength; their crystal pulse now rises from the foot to the top of the plant.

Shading: `matbake.py` `flora_adjust`, applied to the body frames of `TREE*`, `TIBTRE*`, `FONA*` and `BIGBLUE*` (first half of the frames; the second half is the shadow) and only on these. The trunk gets a cylinder normal (tilt 0.85 at its edge, eased in over five rows under the crown), the crown an ellipsoid normal over its own spread mixed 60 percent over the art-derived normal (fading out over six rows below the crown), and sparse pixels (local opaque density under 55 percent: twigs, the rim of a gap) are flattened by up to 70 percent so a branch is not rim-lit like a solid body. AO: the lower crown interior darkens by up to 30 percent, the trunk foot by 25 percent, sparse pixels lose their cavity darkening. Both the sun shading (`Sun_Ratio`) and the lamp light read these texels, so both follow the trunk and crown split. The art-derived part of the normal still carries the drawn light direction.

## Per flora type

| Type | Sway | Shading |
|---|---|---|
| Leafy trees (TREE01 to 25, temperate and snow) | rigid trunk, crown moves most at its top and outer branches | cylinder trunk, ellipsoid crown, gaps unlit at the rim |
| Conifers and tall narrow trees | same; the crown starts where the skirt widens | same |
| Dead trees and bare branches (TREE16 and others) | no wide row: split at 45 percent, twigs move with the upper half | trunk cylinder, branches flat and unoccluded |
| Tiberium trees (TIBTRE01 to 03) | own strength (kind 13); trunk rigid, the glowing crown moves | long trunk cylinder, small crown |
| Fona and bushes (FONA01 to 15) | all crown: moves from the foot up with a lower, softer profile | one ellipsoid |
| Tiberium crystal cluster (BIGBLUE3) | own strength (kind 13), wide from the foot so all crown | ellipsoid, no trunk |
| Veinholes, veins | own effects, not changed | not changed |

The terrain-object set has no cactus or separate bush sprites; the Fona blobs are the bush case, and anything else matched by the names above gets the same rule.

## Files

`code/florastruct.h`, `code/spritefx.cpp/.h`, `code/gpusprite.cpp`, `code/shaders/fs_gpusprite.sc`, `tests/florastruct/`, `tools/matbake/florastruct.py`, `tools/matbake/matbake.py`, `tools/matbake/flora_sheet.py`. The rebaked `OBJECTS.MATP` is staged in `tools/matbake/out_flora/` (with `flora_before_after.png`); it is not installed. To install after review, copy it over `C:\Westwood\SUN\MatMaps\OBJECTS.MATP` and keep the old one. `MATBAKE_NO_FLORA=1` bakes the objects as before.

## To tune

`FloraSwayLook` (`florastruct.h`) and the same numbers in `Fx_Flora_Bend`: `TRUNK_RIGID` 0.40, `TRUNK_FLEX` 0.10, `CROWN_EXP` 1.35, `OUTER_MIN` 0.70, `OUTER_MAX` 1.30. `FloraStructureParams`: the crown width test and the bush and bare rules. Baked look (`matbake.py`): `FLORA_CROWN_BLEND` 0.60, `FLORA_TRUNK_BEND` 0.85, `FLORA_SPARSE_FLAT` 0.70, `FLORA_CROWN_AO` 0.30, `FLORA_TRUNK_AO` 0.25.

## Checked and not checked

Checked: the structure algorithm on synthetic sprites (`ctest` florastruct), the shader compile through the worktree build, the baked normals on a before and after sheet (`out_flora/flora_before_after.png`). Known on that sheet: a conifer whose widest skirt reaches the foot (TREE06) splits at the skirt row and shows a visible step in the baked shading there. Not checked: nothing was run in game, so the sway profile and the shaded look are unseen; the C++ and Python structure rules were not compared frame by frame on the real art.
