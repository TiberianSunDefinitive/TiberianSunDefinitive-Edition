# voxeldemo - offline per-pixel lighting demo for voxel vehicles

> Folder roles (one setting, `modernization/paths.json`, read by `paths.ps1` and `tools/sunpaths.py`): `<GAME>` is the installed game (`C:\Westwood\SUN`); `<DEV>` holds `OpenTS-src`, `modernization` and `_worktrees` (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-dev`); `<WORK>` holds `Reference` and generation material (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-work`); `<DIST>` holds packages, backups and archives (`C:\Westwood\SUN-dist`). Read each placeholder as the folder that file names.


Offline only. Nothing here touches the engine, the game build or the game. Python 3 + numpy + Pillow.

## Run
    cd <DEV>\modernization\tools\voxeldemo
    python -I golden.py              # exactness check of the drawer logic (144 cases, expect 0 mismatches)
    python -I run_demo.py            # all 12 vehicles -> out\<KEY>.png, out\_all.png, out\diff_stats.csv, out\diff_summary.txt
    python -I run_demo.py 4TNK HVR   # only some vehicles (calibration is then pooled over those only)
`find_vpl.py` extracted data\VOXELS.VPL, UNITTEM.PAL from the MIX files once (already in data\). Models are read from
modernization\graphics\voxels\<NAME>\. Files: voxcore.py (renderer), scene.py (hull/turret/barrel composition),
lighting.py (models B, C, D, scenes), run_demo.py (sheets + readout).

## What the base render is
A Python port of the engine's software voxel path: Matrix3D (float32 storage, double accumulation), the iso view
(Rotate_X(-60) Rotate_Z(-45)), the fixed-point 8.8 projection T0..T3, the 8 orientation cases, the splat (idx, idx+1)
with last-write-wins walk order, section sort, pinhole fill, Precalculate_Normal_Lookup (WRAP .30 AMB .24 GAIN 1.06
SKY .35), VOXELS.VPL + Fit_Scale_Table true-colour scale, house-colour ramp (GDI Gold 34/160/255, Nod DarkRed
0/235/255), octahedral 15x15 normal code. Hull, turret, barrel are drawn separately in the engine's order.
Also outputs per pixel: real normal (view space), view position, AO, material index.

### Validation (honest)
- golden.py reproduces tests\voxeldraw\voxeldraw.cpp's generator and the six drawers and matches all 144 golden
  hashes in voxelgolden.h exactly. That proves the walk order, splat and drawer logic bit-exact on random data.
- NOT done: a pixel comparison of real models against the engine or against extracted game renders. The planned C++
  harness (link the engine's voxlib.cpp/matrix3d.cpp against real VXL files) was not built. Projection constants on
  real models, the VPL scale fit and the house ramp are therefore ported from reading the source, checked only by
  plausibility (silhouette sizes, colours look like the game). Treat the base picture as "very probably identical,
  not proven".

## Models (all share the same base picture and the same lights)
Light vectors are (right, away, up) leptons relative to the object's sample point (centre + 40 leptons); view frame
= (right, away*.5 + up*.866, -away*.866 + up*.5). 1 screen pixel = 7.54 leptons. Ambient multiplies the unlit colour
first: day (1,1,1), dusk (.55,.58,.66), night (.30,.34,.48) - approximations, not the game's light-level grade.
Light i: colour col_i, strength s_i, R_i = col_i*s_i, reach, KZ (2 ground lights, 1 flash).
Falloff w = (1-q)^2, q = (right^2+away^2+(up*KZ)^2)/reach^2, 0 if q>=1. Directional term
k = 0.55 + (1.75-0.55) * clamp((n.L + 0.5)/1.5, 0, 1).

- A unlit: ambient x base.
- B today (Gpu_Light_Object + fs_gpusprite.sc): one w per light at the sample point; keep = prod(1 - min(1, R_i*w_i));
  gain = 2.0*(1-keep); L = normalised sum of unit light vectors weighted by max(R_i)*w_i; share = |sum|/sum of weights;
  per pixel k from the 225-level decoded normal and L; gain *= 1 + (k-1)*clamp(share,0,1);
  out = min(ambient*base*(1+gain), 1).
- C per-pixel: same constants, but w_i, L_i and k_i evaluated per pixel from the pixel's own view position and the exact
  table normal; keep = prod(1 - min(1, R_i*w_i*k_i*gC)); add = 2.0*(1-keep); out = ambient*(1+add). No specular.
  gC is one global constant fitted so pooled mean added light over all 12 vehicles x 8 lit scenes equals B's
  (value in out\calibration.json; 1.288 in the last run). Far-side floor is B's 0.55.
- D = C plus: added light x AO (voxel hemisphere AO, 15 samples at 1.5/2.5/3.5 voxels, factor 1 - 0.45*occluded);
  plus Blinn-Phong specular per light, V=(0,0,1), exponent 20, amplitude 0.30*w*R_i*(n.H)^20, only where n.L>0,
  times material mask (house-colour ramp 0.45, indices whose VPL shading is constant = emissive 0, rest 1) and AO.
  The material mask is a guess; true emissive indices were not looked up.

Scenes (columns): A day; light from left / right / behind-above (white, 0.5, 330 lep, reach 620, dusk); flash (white 0.70,
reach 302, 120 lep away, day); A night; headlight -60/0/+60 deg around the hull's facing (colour 1,.93,.72, 0.60,
150 lep, 20 lep up, reach 330, night); night with warm structure light (1,.75,.45; .46; reach 560) plus a weaker
opposite-side light. Distances were tuned so lights actually reach the model with the game's reach values (the
brief's 250 lep flash distance would fall outside a 302 reach). DotReach for headlights (330) is my assumption.

## Reading the diff numbers
out\diff_stats.csv: per vehicle, scene, C-vs-B and D-vs-B mean and max |difference| per channel (0..255) over model
pixels, and the surface type (top/left/right/front facing) and bbox position of the maximum. out\diff_summary.txt: roll-up.

## What the engine would need
C needs per-pixel position (depth + screen xy to world) in the voxel pass and the light list (up to ~4 lights) as
uniforms, instead of the single per-object gain/direction/share; the per-light loop moves into fs_gpusprite.sc.
D additionally needs a per-voxel AO channel and a material mask (e.g. in the spare palette/normal texture bits)
and the view vector. The exact normal (not the 225-code) would need a normal-table texture or a wider normal channel.

## Known limits
Static single poses only (no motion, no turret/hull animation), no weather grade, shader rounding/quantisation of the
real GPU path is not reproduced, NormalType-0 sections not handled, Titan/Wolverine are SHP walkers (no voxels).
