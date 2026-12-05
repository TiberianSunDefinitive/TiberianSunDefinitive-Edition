# tools/latgen: generated ground transition pieces

Design and file formats: `docs/lat_generation.md`. Everything here only reads the game data; outputs go where you
name them. Run with `py -I`.

| Script | What it does |
| --- | --- |
| `make_masks.py <out> [sheet.png]` | The 15 `alphlatNN.png`: seven read from the owner's picture, eight measured from the stock sand pieces; optional sheet |
| `make_fix_masks.py <out> [sheet.png]` | The 24 `alphfixRR_MM.png` corner ramp fix-up masks, bands measured from the stock `rmpfx` tiles; optional sheet |
| `make_slope_masks.py <alphlat folder> <out> [sheet.png]` | The 20 `alphslopNN.png` slope masks: seventeen read from the owner's picture (outline from the stock slope art), 13, 19 and 20 derived from `alphlat03` and the slope geometry; optional sheet |
| `scan_stock_maps.py [first temperate] [first snow] [count]` | Reads every stock map and reports any cell whose tile number a generated set or placeholder could take |
| `make_test_map.py <stock map> <out map> [first tile]` | A test map with three samples of the generated ground (overlays removed) |
| `make_slope_test_map.py <stock map> <out map> <x> <y> [radius] [first slope tile]` | A test map for ground on slopes: four quadrants round a cell (automatic sand, placed sand slopes, placed grass slopes in sand, automatic grass) |
| `editor_files.py <export> <editor ini> <out> [sheet.png]` | Checks the game's editor export against the editor's theatre file; writes a merged copy and the tiles |
| `stockmask.py` | Measures the stock transition pieces (prints each piece's neighbour case) |
| `edge_report.py <masks> [sheet.png]` | Checks each `alphlat` mask against its neighbour case, edge by edge: black edge pixels, how deep the black reaches, and a flag where an edge contradicts the case or its band is thin; optional sheet |
| `pic07_edge_flags.py <edge sheet> <out.png>` | Picture 07 of lane lat-1306: the edge sheet with crops of game frames the lane already took |
| `render.py <sheet.png>` | Study sheet of stock ground, slope and fix-up tiles |
| `tsdata.py` | Shared readers: archives, tile files, theatre INI, map tile packs |
| `data/` | The files as packed into `game-src/EXPAND99`: `LATGEN.INI`, `alphlat01`-`15.png`, `alphfix*.png`, `alphslop01`-`20.png` |
