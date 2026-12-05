# Snow water masks

Makes `game-src/EXPAND99/snowwater_<tile file>.png`, the hand-made water masks of the snow theatre's waterfalls, cliff/water
pieces and water slopes (engine: `code/watermask.h`; docs `gpu_lighting.md` 27.3 "Snow water masks"). Run from this folder:

- `py -I make_masks.py <out folder>`: the automatic classes (`classify.py`: the art's unlit colour, smoothed, and the temperate
  counterpart's water) with the corrections of `corrections.json` applied, one PNG per tile. Then copy into `game-src/EXPAND99`
  as `snowwater_<file name in lower case>.png` and pack with `tools/mix/pack_game_data.ps1`.
- `py -I rv1.py <mask folder> <tile> <out.png> [scale]`: the art and its mask side by side on a 10 px grid (for corrections).
- `py -I review.py <mask folder> <out.png> <tile> ...`: the art and the mask laid over it.

`corrections.json` holds the by-eye corrections per tile (coordinates in mask pixels); a tile not named there (the 28 WCliff
pieces, ice cliffs over frozen water) is ice throughout. Colours: white foam and falling water, (0, 70, 255) open water,
(0, 220, 220) ice and snow, (150, 80, 20) rock, transparent outside the art. The tile art is read from the stock archives through
`tools/mix/index.pkl` (`tl.py`).
