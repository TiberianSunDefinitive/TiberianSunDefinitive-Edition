# Sprite in-between pilot (lane smooth-1304, owner answer 8)

Offline pilot for `docs/_triage/plan-sprite-frames.md` section 10: twice the frame count for three animations,
shown next to the originals for the owner's verdict. **Nothing here is installed.** No file goes into `game-src`
or the game folder until the owner approves a route.

| Animation | Frames | Why it is in the pilot |
|---|---|---|
| `E1` walk (8 facings x 6 frames, shadow from frame 292) | 48 pairs | the hard case: thin limbs crossing |
| `SMOKEY` | 10 pairs | the easy case: a soft cloud |
| `EXPLOSML` | 13 pairs | large motion and debris |

## Routes

- **flow**: classic optical flow, OpenCV DIS (medium preset) on a 4x enlarged grey image, both directions; both
  frames are warped to t = 0.5 and blended. Deterministic, no model.
- **rife**: RIFE 4.25 (hzwer/Practical-RIFE, MIT, weights MIT per the README) from the vetted local install in
  `tools/upscale/interp` (see `tools/upscale/SOURCES.md`), run on the CPU in the ComfyUI embedded Python
  (`tools/upscale/comfy/.../python_embeded`, torch). Used only when both are present.
- No generative model on any animation; none will ever be used on soldiers (owner rule).

Back to sprite form: alpha thresholded at 0.5; colour snapped to the palette indices that occur in the source pair;
team colour (indices 16-31) carried as its own plane and snapped to the 16-31 ramp; the infantry shadow interpolated by
the flow of its own (blurred) mask and thresholded.

## Run

```
py -I C:/Westwood/SUN-dev/modernization/tools/sprite_pilot/sprite_pilot.py            (all three, both routes)
py -I C:/Westwood/SUN-dev/modernization/tools/sprite_pilot/sprite_pilot.py --anim SMOKEY --no-rife
```

Needs `cv2`, `numpy`, `PIL` in the system Python (present). Reads the extracted stock SHPs in
`modernization/graphics/{infantry,anims}` and the palettes in `modernization/graphics/palettes`, read only. About
20 seconds for all three on the CPU.

## Output

- `modernization/graphics/_sprite_pilot/<anim>/<flow|rife>/x2/`: the in-betweens as indexed PNG (index 0
  transparent, `_shadow` files for E1) and `index.json` (which simulation frames each one sits between).
- `docs/_triage/shots-fixes-1300/smooth-1304/pilot_<anim>_sheet.png`: contact sheet, original (each frame shown
  twice, so the columns line up in time) over flow 2x over RIFE 2x; a yellow bar marks a made in-between.
- `docs/_triage/shots-fixes-1300/smooth-1304/pilot_<anim>.gif` (E1: facings 0 and 2): original, flow and RIFE
  side by side in step, at the speed-4 frame time.

The earlier, wider pilot of 2026-11-27 (cross-fade, Farneback, DIS, RIFE, FILM, leave-one-out scores) is in
`modernization/graphics/_frames_pilot` and `tools/upscale/interp`; its numbers are in
`docs/_triage/queue/w2/result-wave-1215.json`.
