# Territories on the v2 mission-selection maps

The v2 mission-selection screen (`code/shellmapsel.cpp`, the Earth view shown after a campaign mission is won) draws three kinds of ground over the Earth: GDI-held (amber), Nod-held (red) and the regions on offer (green, one per choice). All of it comes from `Shell\CAMPAIGNMAP.TXT`, one block per stage of `MAPSEL.INI` and `MAPSEL01.INI`:

```
stage LABEL MOVIE
fit MEDIAN_KM P80_KM
ring G|N|T<key> lat lon lat lon ...      rings of one layer fill even-odd
target key lat lon STAGE                 the reticle of a selection (Tiberian Sun stages only)
```

The screen rasterises a stage's rings onto a lat/lon grid and traces their edges. It does not clip them to the coast itself, so what is in the file is what is drawn. The file layout is unchanged by this work.

The World Domination Tour does not use this file. Its territories are in `Shell\WDTMAP_V2.TXT` (see `wdt-tour-screen.md`); since 26.12.13 they are fitted to the coast by `tools/wdt/snap_wdt_map.py` and include a third theatre, East Asia.

## What was wrong

The first version of the file was traced from the original 640 by 400 map-selection movies (`modernization\tools\mapsel\extract_mapsel.py`; the raw trace is kept as `modernization\tools\mapsel\work\CAMPAIGNMAP.traced.TXT`). That gave four faults, all visible on the Turkey and Cyprus screen the user sent:

- Straight cuts. The original overlays are cut by the movie's map area (an L-shaped polygon, 2,2 to 637,300 with the list panel's corner taken out). Where Turkey, Algeria or Russia ran past that edge, the territory stopped on a straight line (in lat/lon a slightly curved one). Territory also ended on the edge of the lat/lon raster the trace was made on.
- Holes. The lake mask is cut out of the land, and the trace followed it, so lakes (Tuz Golu in Turkey) and lagoons showed as holes, and scraps of the original art's dither showed as hundreds of specks and slivers.
- Hand-painted blobs. The original overlays were drawn by an artist on a different projection, so their borders neither followed the coast nor any border. Whole countries were half covered.
- Firestorm. Its map-selection art is not in the installed files, so Firestorm stages had no data at all.

## How the file is made now

`modernization\tools\territories` rebuilds the shapes from geography and keeps what the original screens said.

1. `build_campaign.py` reads the raw trace. For each Tiberian Sun stage it finds the original frame in lat/lon (using the projection fitted by `extract_mapsel.py`) and, for each Natural Earth 1:10m province (admin 1, or the country where Natural Earth has no provinces), measures how much of the province's land inside the frame the original overlays covered. A province goes to GDI or Nod when the overlay of that side covers at least half of it, and to a region on offer when that region's overlay covers at least 42 percent. Provinces the frame cut off inherit from their country when the country's in-frame ground is 60 percent one side. Turkey (`WHOLE` in the tool) inherits at 50 percent when the other side holds none of it, and its provinces wholly outside the stage's raster are included. The frame cut Turkey along its whole length on the NOD00, NOD01, NOD02 and NOD05 screens, so under the 60 percent rule GDI's Turkey there ended on an inland line well short of the Black Sea, the fault the user reported. It now reaches the Black Sea coast and Thrace; the south-east (Gaziantep to Hakkari), which the original left unpainted, stays neutral. The rule was not widened to every country: at 50 percent it also turned all of Saudi Arabia Nod and a detached piece of Kazakhstan GDI on GDI28 and GDI29, and Bavaria into a detached Nod island on NOD24 to NOD30. A province that holds the original reticle belongs to its region on offer.
2. Every region on offer gets at least one province. Two regions that fall in one province share it, cut along the outlines of the original regions and bent by a fixed smooth warp so the border is not a straight line (Texas on the NOD15 and NOD16 screens).
3. Small neutral pockets surrounded by one side, and small scraps of one side inside the other, are absorbed. The label map is smoothed with a 0.28 degree Gaussian taken over land only, so inland borders are approximate and smooth and coasts are not touched.
4. Each territory is traced and cut to the 1:10m land mask (Natural Earth land with lakes of scale rank 7 or lower cut out, the same mask as `EARTHVEC.BIN`), so coasts are exactly the map's coasts. The cut keeps no hole under 100,000 square kilometres or narrower than 0.3 degrees, no strip narrower than 0.16 degrees, and no part under 1,500 square kilometres (600 for a region on offer). Islands above those sizes stay with the side that holds their province. Edges are simplified to 0.008 degrees.
5. `build_firestorm.py` adds the sixteen Firestorm stages. Stage `FSGDI0n` is the screen shown after mission n and offers mission n+1 under click colour n+1, as `MAPSEL01.INI` numbers it. Its offered region is the provinces of the place that mission is set in, and the missions already won are the side's own ground (amber for GDI, red for Nod). There is no enemy ground, because nothing in the game data says where it is.

`Shell\CAMPAIGNMAP.TXT` is now 78 stages and 877 rings, about 6.0 MB (the first version was 62 stages and 4,166 rings, 5.6 MB). The reticle (`target`) lines are unchanged. Firestorm stages carry none, so the screen keeps the places of `shellmapsel.cpp`.

## Regenerating

Needs Python with numpy, scipy, pillow, shapely, scikit-image and pyshp. If they are not installed, point `TERRITORY_PYLIB` at a folder holding them. The Natural Earth files are fetched into `modernization\tools\naturalearth10m` on first use (`NE_DIR` moves it).

```
py build_campaign.py  mapsel\work\CAMPAIGNMAP.traced.TXT  work.TXT  --report report.json
py build_firestorm.py work.TXT  Shell\CAMPAIGNMAP.TXT  --report fs_report.json
py verify_campaign.py Shell\CAMPAIGNMAP.TXT
py render_campaign_sheets.py Shell\CAMPAIGNMAP.TXT <sheet prefix>
py territory_list.py report.json fs_report.json Shell\CAMPAIGNMAP.TXT list.txt
```

`build_campaign.py` takes about ten minutes. `verify_campaign.py` reports holes, specks, overlaps between layers, a region with no territory and edges longer than a degree that follow neither a coast nor a province border. `render_campaign_sheets.py` draws every stage over the land mask, four to a sheet.

## Checked

Every stage was rendered before and after and looked at (`docs\_triage\evidence\territories\before_*.png`, `after_*.png`; `territory_list.txt` has each stage's regions). On the final file `verify_campaign.py` reports no hole, speck or overlap and every region on offer has a territory. Its six remaining reports are one edge, the Libya to Chad and Niger border, a straight 4.6 degree line on the NOD02 to NOD11 screens that is a real border.

Built and checked offline. The screen has not been run with the new file ("built, not run").

## Limits

- Inland borders are the provinces' borders, smoothed. Where Natural Earth's province lines are straight (the western United States, the Libyan and Egyptian deserts) the territory edge is a straight line, but it lies on a real border and on the border line the map draws.
- The held ground follows the original screens only as well as whole provinces allow. A province half covered by a blob goes wholly to one side or to nobody, so Egypt and south-east Turkey are sometimes neutral where the original painted part of them.
- Names against reticles (2026-11-20, bb22): the approximate places `NOD6B` (now Cortez, Colorado), `NOD6C` (Lordsburg, New Mexico), `NOD9A` (Luneburg Heath, Germany) and `GDI9C` (West Pomerania, Poland) were moved onto the original reticles, so name and highlight agree. `GDI9C`'s reticle lies in the sea between Pomerania and Bornholm; its place is the nearest Polish coast. Two named places still disagree with their reticles and were left, because they are not marked approximate and the reticle fit could be the error: `NOD5A` ("Lubbock, Texas", reticle about 70 km west in New Mexico) and `NOD6A` ("Las Vegas, Nevada", reticle near Prescott, Arizona).
- Firestorm's 18 missions (`FSGDI01..09`, `FSNOD01..09`) follow the verified canon / theatre locations in `shellmapsel.cpp` and `build_firestorm.py`: `FSGDI02` and `FSNOD02` share Colony 3 (Bavaria, Central Europe), `FSGDI03` uses adjacent Alpine winterland (Tyrol/Salzburg/Vorarlberg) for its `SNOW` theatre, `FSNOD06` uses Alpine Central Europe (Switzerland) for its `SNOW` theatre, and `FSGDI09` / `FSNOD09` share CABAL's Primary Core in Central Africa (`Equateur`, DRC). The rebuilt file is staged at `modernization\tools\territories\staged\CAMPAIGNMAP.TXT` and deployed to `Shell\CAMPAIGNMAP.TXT`.
- Regions on offer are as wide as the original's: `GDI6B` is the whole of Central America, `NOD4B` the southern Balkans.
- Lake Nasser shows as a narrow notch in Egypt's southern edge, as it is in the land mask.
- Firestorm has no enemy ground and its regions are chosen by hand in `build_firestorm.py` (provinces by name).
- A few hairline strips remain along rivers that the land mask cuts as lakes (the Colorado River on the NOD13 screen).
