---
format_id: theater-control
title: Theater control files
summary: Defines theater-wide tile-set indices and the properties of each tile set.
kind: file
filenames:
  - "<Theater root>.INI"
key_scopes:
  - file: theater control file
source_files:
  - code/isotype.cpp
  - code/_theater.cpp
  - code/theater.h
  - code/theatertraits.h
  - code/tiledigest.h
  - code/hdjoins.h
  - code/gputerrain.cpp
---

Each theater carries a root name, and its control file is that root plus `.INI`: `TEMPERAT.INI` for the temperate theater, `SNOW.INI` for snow and `PACIFNW.INI` for Pacific Northwest. Once the map's `[Map] Theater=` value is known, the theater's archives are mounted, its palette is loaded and the control file is read — but only when that value differs from the theater already loaded, so a scenario that reuses the current theater keeps the tile types it already holds. A loose control file, or one in [an archive mounted at startup](/formats/mix/#mounting-and-search-order), takes precedence over one in the theater's own archives. Reading the file discards the previous theater's tile types and loads the shared cell-shadow shape and the theater's own slope-depth shapes; individual tile artwork is loaded afterwards, on demand, for the tiles a map actually places.

The Pacific Northwest theater builds on the temperate one, whose archives stay mounted behind its own. Theater art with no `.PNW` file is drawn from the `.TEM` file of the same name. Such art takes the colors of the ground from `ISOTEM.PAL`, for which it was painted, and all others from the palettes of the Pacific Northwest theater. The theater needs its control file and its three archives, `ISOPNW.MIX`, `PNW.MIX` and `PACIFNW.MIX`. The game looks for these four before it mounts the three archives, so `PACIFNW.INI` must be a loose file or lie in an archive mounted at startup; a copy inside one of the three is not found. Where one of the four is missing, the random map generator and the multiplayer map lists do not offer the theater, and a map, a saved game or a network game that asks for it is refused with a message. The multiplayer match check covers the control file of every theater and, for this one, the land type, height and ramp of each tile file.

`[General]` assigns tile sets to engine roles: the clear ground, the water set, the cliff set, the height ramp base, and the rest. Its values are tile-set numbers — the `NNNN` of a `[TileSetNNNN]` section — and not tile indices. Each is resolved to a live tile index during the pass that reads the numbered sections, so a role naming a set that pass never reaches stays unresolved.

Numbered sections are read in order from `[TileSet0000]` upward, with the number zero-padded to four digits.

:::caution[A numbering gap truncates the theater]
Reading stops at the first missing [`TilesInSet`](/keys/tilesinset/), not at the highest number present. A set appended above a gap is never read and its tiles never join the theater's list; a `[General]` role naming the gap or a number above it stays unresolved. A negative value other than the missing `-1` sentinel is reported and ends the same contiguous load.
:::

Two roles are the exception to that run. [`HalfCliffSet`](/keys/halfcliffset/) and [`HalfCliffRamps`](/keys/halfclifframps/) name sections above the gap on purpose: once the run and the generated ground sets are read, each is read at a fixed first tile, 1300 and 1340, and the set and tile numbers between are filled with empty sets and tiles that have no image. The same tile number then means the same half cliff piece in every theater. The set of the narrow bridges, [`NarrowBridgeSet`](/keys/narrowbridgeset/), follows at 1380.

Behind these, forty-six more sections are read at fixed first tiles. No role names them: a theater holds the set when its control file has the section.

| Section | First tile | Most tiles | Set |
| --- | --- | --- | --- |
| `[TileSet0103]` | 1416 | 20 | Paved roads of two lanes, two cells wide |
| `[TileSet0104]` | 1436 | 20 | Paved roads of one lane, one cell wide |
| `[TileSet0105]` | 1456 | 24 | Footpaths |
| `[TileSet0106]` | 1480 | 60 | [Creeks](#creeks) |
| `[TileSet0107]` | 1540 | 30 | Further beach pieces, behind those of [`BeachPieceSet`](/keys/beachpieceset/) |
| `[TileSet0108]` | 1570 | 60 | [Sea walls](#walls-and-small-bridges) with a paved road of one lane |
| `[TileSet0109]` | 1630 | 60 | [Retaining walls](#walls-and-small-bridges) |
| `[TileSet0110]` | 1690 | 30 | [Small bridges](#walls-and-small-bridges) |
| `[TileSet0111]` | 1720 | 60 | [Sea walls](#walls-and-small-bridges) with a footpath |
| `[TileSet0112]` | 1780 | 80 | [Rock slopes](#rock-slopes) in the place of cliffs |
| `[TileSet0113]` | 1860 | 80 | [Rock slopes](#rock-slopes) in the place of half cliffs |
| `[TileSet0114]` | 1940 | 60 | [Feet](#rock-slopes) of both |
| `[TileSet0115]` | 2000 | 10 | [Road tunnels](#tunnels) with a concrete portal, lit |
| `[TileSet0116]` | 2010 | 10 | [Road tunnels](#tunnels) cut into raw rock |
| `[TileSet0117]` | 2020 | 10 | [Railway tunnels](#tunnels) with a stone arch |
| `[TileSet0118]` | 2030 | 10 | [Railway tunnels](#tunnels) with a concrete portal, lit |
| `[TileSet0119]` | 2040 | 80 | [Steps](#stepped-escarpments) of escarpments |
| `[TileSet0120]` | 2120 | 60 | [Shelves](#stepped-escarpments) between the steps |
| `[TileSet0121]` to `[TileSet0123]` | 2180, 2260, 2340 | 80, 80, 60 | [Slopes of grey gravel](#other-kinds-of-slope): full, half, feet |
| `[TileSet0124]` to `[TileSet0126]` | 2400, 2480, 2560 | 80, 80, 60 | [Forest slopes](#other-kinds-of-slope): full, half, feet |
| `[TileSet0127]` | 2620 | 80 | [Landslides](#landslides) that fall to the south |
| `[TileSet0131]` to `[TileSet0133]` | 3060, 3140, 3220 | 80, 80, 60 | [Slopes of pale gravel](#other-kinds-of-slope): full, half, feet |
| `[TileSet0134]` to `[TileSet0136]` | 3280, 3360, 3440 | 80, 80, 60 | [Slopes under low plants](#other-kinds-of-slope): full, half, feet |
| `[TileSet0137]` | 3500 | 80 | [Landslides](#landslides) that fall to the east |
| `[TileSet0160]` and `[TileSet0161]` | 4540, 4570 | 30 each | [Ploughed fields](#farms) with rows along X and along Y |
| `[TileSet0162]` and `[TileSet0163]` | 4600, 4630 | 30 each | [Stubble fields](#farms), likewise |
| `[TileSet0164]` and `[TileSet0165]` | 4660, 4690 | 30 each | [Fields with a crop](#farms), likewise |
| `[TileSet0166]` and `[TileSet0167]` | 4720, 4750 | 30 each | [Abandoned fields](#farms), likewise |
| `[TileSet0168]` | 4780 | 40 | [Farm tracks and ditches](#farms) |
| `[TileSet0169]` | 4820 | 30 | [Cranberry bogs](#farms) |
| `[TileSet0170]` | 4900 | 24 | [Quays, wharf heads and boat ramps](#harbors) |
| `[TileSet0171]` | 4924 | 24 | [Wharves](#harbors) on piles |
| `[TileSet0172]` | 4948 | 12 | [Floating docks](#harbors) |
| `[TileSet0173]` | 4960 | 16 | [Breakwaters](#harbors) |

Sets 128 to 130 with the tiles 2700 to 3059, sets 138 to 159 with the tiles 3580 to 4539 and the tiles 4850 to 4899 are kept free. Where one of these sets is empty or too large, a `[HALFCLIFF] ERROR` line in the debug log says so and its tile numbers stay empty; the others keep theirs. The same line names a missing one of the first three where the file has another of them. A map cell with an empty number becomes clear ground. Only the Pacific Northwest control file has these sections.

The Pacific Northwest theater keeps the numbers of the temperate sets and adds its own behind them. Five roles name these: [`DryShoreSet`](/keys/dryshoreset/) and [`DryRiverSet`](/keys/dryriverset/) for rivers without water, [`SwampPatchSet`](/keys/swamppatchset/) for single pools, [`BeachPieceSet`](/keys/beachpieceset/) for what lies on a beach and [`MountainSet`](/keys/mountainset/) for mountain blocks. A theater that leaves a role out does without what it is for. Two sections of the file tell the random map generator what to do with artwork of this theater: [`[Mountains]`](#mountain-blocks) for the tiles of the mountain set and [`[Undergrowth]`](#undergrowth) for plants.

The number of tile sets a theater may declare is not capped. A set's
[`MarbleMadness`](/keys/marblemadness/) and
[`NonMarbleMadness`](/keys/nonmarblemadness/) values name another numbered set; the tile's
offset inside its own set is applied inside that target. An absent target or an offset past
the target's `TilesInSet` becomes no alternate and is reported rather than crossing into
the next set.

Artwork for a set is named from its [`FileName`](/keys/filename/) plus a two-digit index starting at `01`, extended with the theater's file suffix: `FileName=RVCLIF` with `TilesInSet=8` loads `RVCLIF01.TEM` through `RVCLIF08.TEM` in the temperate theater, the `.SNO` equivalents in snow and the `.PNW` ones in Pacific Northwest. A trailing lowercase letter marks an alternate for the same tile — `RVCLIF01a`, then `RVCLIF01b` — and reading alternates stops at the first letter with no file. A Pacific Northwest tile with no `.PNW` file takes the `.TEM` file and that file's alternates; the two are never mixed within a tile. When a theater file is missing, the loader retries the same name with the marble-madness extension — `.MMT` in temperate and Pacific Northwest, `.MMS` in snow — unless the set carries [`NonMarbleMadness=0`](/keys/nonmarblemadness/).

A third kind of section is optional: one named by a set's own [`SetName`](/keys/setname/) value supplies per-tile animation for the set's base tiles — lettered alternates never carry one. `Tile<NN>Anim` names the animation for tile `NN` of that set, and `Tile<NN>XOffset`, `Tile<NN>YOffset`, `Tile<NN>AttachesTo`, and `Tile<NN>ZAdjust` are read once that animation resolves.

```ini title="TEMPERAT.INI"
[General]
ClearTile=0     ; tile-set numbers, not tile indices
WaterSet=21
CliffSet=10
ClearToRoughLat=14

[TileSet0631]      ; example set; 0631 is the number a [General] role would name
SetName=Riverbank cliffs
FileName=RVCLIF    ; loads RVCLIF01.TEM through RVCLIF08.TEM
TilesInSet=8
Morphable=no
AllowToPlace=yes
AllowTiberium=no

[Riverbank cliffs] ; named by this set's SetName
Tile03Anim=MYFALLS ; AnimType registered in rules.ini
Tile03ZAdjust=-12
```

## Daylight of HD art

`[Look]` sets how a theater's own HD art is shown by day: its ground, overlays and terrain objects. Units, structures, effects, Tiberium and walls keep their colors, and so does everything in 8-bit art.

| Field | Without it | Value |
| --- | --- | --- |
| `DayGain` | `1` | Factor of the brightness, `0.5` to `2`. |
| `DayContrast` | `1` | Contrast round a brightness of 70 of 255 at an unchanged hue, `0.5` to `2`. What comes out above 200 is held back softly. |

Both fade out toward night.

```ini title="PACIFNW.INI"
[Look]
DayGain=1.10
DayContrast=1.16
```

## Ground vents

`[GasVents]` sets what the gas of terrain objects with [`GasVent=yes`](/keys/gasvent/) does to infantry. The vents are harmless in a theater without the section.

| Field | Without it | Value |
| --- | --- | --- |
| `Damage` | `0` | `0` to `1000`: the strength a soldier loses in each of the four seconds of a puff. `0` turns the vents off. |
| `Rate` | `45` | `10` to `3600`: seconds from one puff of a vent to its next, on average. From one to the next it takes half to one and a half times as long. |
| `Reach` | `1.2` | `0` to `5`: cells round the middle of the vent |
| `Floor` | `30` | `1` to `100`: percent of its full strength a soldier always keeps |

```ini title="PACIFNW.INI"
[GasVents]
Damage=4
Rate=45
Reach=1.2
Floor=30
```

A map may hold the section as well. Its fields stand over those of the theater from the start of the match; after loading a saved game the values of the theater count again.

## Mountain blocks

`[Mountains]` says what the tiles of [`MountainSet`](/keys/mountainset/) are, for [the mountains of generated maps](/systems/map-generation/#mountains). `Set` repeats the number `MountainSet` names; if it holds another one, the section is ignored. Every other line stands for one tile. Its key is the tile's place in the set, counted from `1`, and its value has four fields:

| Field | Value |
| --- | --- |
| Kind | One of the kinds below |
| Joints | The sides where the next block of a range joins: letters out of `W`, `E`, `N` and `S`, or `-` for none |
| Water | The sides whose foot stands in water, written the same way |
| Weight | `1` to `100`: how often the block is taken, against the others that fit the place |

X grows to the east and Y to the south. A block with a joint covers 8 by 8 cells. Of those without one, a `massif` may cover up to 16 by 16, a `crag` or `needle` up to 7 by 7 and the others up to 8 by 8. Larger ones are never taken. A `giant` may have any size.

| Kind | Joints | Water | Block |
| --- | --- | --- | --- |
| `range` | `WE` or `NS` | `-` | Straight piece of a range |
| `corner` | Two that meet | `-` | Bend |
| `spur` | Three | `-` | Piece where another range branches off |
| `end` | One | `-` | End of a range; an `end,W` closes it in the east |
| `fall` | `WE` or `NS` | `-` or one | Waterfall with a pool at its foot, which opens at the fourth to sixth cell: to the south on a `WE` block and to the east on an `NS` one, or to the north and the west with `N` and `W` in the third field |
| `taken` | `WE`, `NS` or `-` | `-` | Piece overgrown with crystals, or a lone rock that stands beside such a piece |
| `spring` | `WE` or `NS` | `-` | Piece with liquid Tiberium running down |
| `coast` | `WE` or `NS` | One | Piece with its foot in the water |
| `headland` | One | One or more | End of a range in the water |
| `massif`, `crag`, `needle` | `-` | `-` | Lone rock |
| `slide` | `-` | `-` | Landslide units can cross |
| `stack` | `-` | `-` | Rock in open water |
| `giant` | `-` | `-` | Lone mountain for the [land beyond the playable area](/systems/map-generation/#land-beyond-the-playable-area) |

A range needs a straight piece and both ends for one of the two axes. Where neither axis has them, generated maps have no mountains. Every other kind is optional: a turn, a coast or a waterfall is made only where the table has the blocks for it.

```ini title="PACIFNW.INI"
[General]
MountainSet=86

[Mountains]
Set=86
1=range,WE,-,10   ; the first tile of set 86
2=range,WE,-,8
7=end,W,-,5
8=end,E,-,5
17=massif,-,-,6
29=coast,WE,S,5   ; joins dry pieces in the west and east, its south side is in the water
```

`[MountainHeights]` says how high the rock of these blocks is drawn. All cells of a mountain lie on the level of the ground around it, and the rock stands in the picture alone. The light goes by this table: the shadow of the mountain, its side away from the sun, and how far lamps reach. Units and shots go by the cells.

Each line stands for one tile, its key the tile's place in the set as above. The value holds one character for every cell of the block's rectangle, without separators: first the northernmost row from west to east, then the next one.

| Character | Meaning |
| --- | --- |
| `0` to `9` | The rock is 0 to 9 levels higher than the ground of the block |
| `A` to `Z` | 10 to 35 levels higher |
| `-` | The block has no tile here |

A block without a line counts as high as its cells. So does one whose line does not hold a character for every cell, and the debug log names it.

```ini title="PACIFNW.INI"
[MountainHeights]
19=000-023114510110   ; a crag of 4 by 4 cells, up to five levels high
```

## Creeks

The 38 tiles of `[TileSet0106]` are the pieces of a creek, in this order. The [creeks of generated maps](/systems/map-generation/#creeks) are laid from them, and a map can hold them where it likes. Water crosses the edge of a piece in the middle of an open side, so two pieces join where their open sides meet. X grows to the east and Y to the south, and cells are counted from `0`.

| Tiles | Piece | Cells | Open sides |
| --- | --- | --- | --- |
| 1480, 1481 | Straight | 1 by 1 | W and E; N and S |
| 1482 to 1485 | Bend | 1 by 1 | N and E; E and S; S and W; W and N |
| 1486 to 1489 | Two creeks that meet | 1 by 1 | N, E and W; N, E and S; E, S and W; N, S and W. The water leaves by the last |
| 1490 to 1493 | End | 1 by 1 | N; E; S; W |
| 1494 to 1497 | On a plain slope | 1 by 1 | N down to S; E down to W; S down to N; W down to E |
| 1498, 1499 | Swing | 3 by 2 | W of 0,0 and E of 2,1; W of 0,1 and E of 2,0 |
| 1500, 1501 | Swing | 2 by 3 | N of 0,0 and S of 1,2; N of 1,0 and S of 0,2 |
| 1502 to 1505 | Wide bend | 2 by 2 | N of 0,0 and E of 1,1; E of 1,0 and S of 0,1; S of 1,1 and W of 0,0; W of 0,1 and N of 1,0 |
| 1506 to 1509 | Spring among stones | 2 by 2 | N of 0,0; E of 1,0; S of 1,1; W of 0,1 |
| 1510, 1511 | Pool | 3 by 3 | W of 0,1 and E of 2,1; N of 1,0 and S of 1,2 |
| 1512 to 1515 | Mouth in a straight shore piece | As the 4th, 12th, 20th and 28th shore tile | On the land side; the lake or sea lies S, E, N and W |
| 1516, 1517 | Fall over a cliff | As the 2nd and 22nd cliff tile | At the top and at the foot, falling to S and to E |

A mouth or a fall has the cells, heights and land types of the tile it replaces and goes by its `AllowBurrowing` and `ShadowCaster`, so it fits wherever that tile fits. All other pieces are rough ground. No structure can be placed on any of them, and no veins spread over them, whatever their [`AllowVeins`](/keys/allowveins/) says.

## Walls and small bridges

A sea wall is a shore piece with a wall towards the water and a road on it, and a retaining wall is a half cliff piece with a wall for its face. Each stands for one plain piece: it has that piece's cells and heights, and wherever the game asks what a tile is, it takes the wall for the plain piece. The [ways of generated maps](/systems/map-generation/#ways-and-walls) are laid from these sets, and a map can hold them where it likes.

| Tiles | Stands for | What it is |
| --- | --- | --- |
| 1570 to 1609, 1720 to 1759 | The first forty of [`ShorePieces`](/keys/shorepieces/), in their order | A sea wall with a road, or with a footpath |
| 1610 to 1617, 1760 to 1767 | Shore pieces 4, 12, 20 and 28, two each | An end of the wall, which goes on to W and E of piece 4, N and S of 12, W and E of 20, N and S of 28. The road leaves it on the land side |
| 1618 to 1621, 1768 to 1771 | Shore pieces 4, 12, 20 and 28 | The wall with steps down to the water |
| 1622 to 1625, 1772 to 1775 | Shore pieces 4, 12, 20 and 28 | The wall where it has fallen down |
| 1630 to 1669 | The forty of [`HalfCliffSet`](/keys/halfcliffset/), in their order | A retaining wall |
| 1670 to 1677 | Half cliff pieces 2, 22, 29 and 38, two each | An end of the wall, which goes on to W and E, N and S, W and E, N and S |
| 1678, 1679 | Half cliff pieces 8 and 18 | The wall with a stair, which nobody can climb |
| 1680, 1681 | Half cliff pieces 2 and 22 | The wall where it has fallen down |
| 1690 to 1699 | None | A bridge over a creek for one lane, two lanes and a footpath, each along X and then along Y, and wooden ones for one lane and a footpath. The creek crosses in the middle |

The cells of the road or footpath have the Road land type, where a plain shore is Beach, which closes it to infantry, tracks and wheels. Hover and amphibious units cross a sea wall as they cross a plain shore, and a retaining wall lets nothing through that a half cliff would stop. No structure can be placed on any of these tiles, on the water cells of a sea wall either, no vehicle deploys into one there, no mine can be laid there, and no veins spread over them.

## Farms

The tiles of `[TileSet0160]` to `[TileSet0169]` are clear ground with a picture of their own. The ground beside them meets them as it meets clear ground, so a field needs no rim against sand, rough or green ground, and the [low plants](#low-plants) of clear ground do not grow on it. What can stand, drive, dig or spread there is up to the land types of the tiles and to the [`Morphable`](/keys/morphable/), [`AllowBurrowing`](/keys/allowburrowing/) and [`AllowTiberium`](/keys/allowtiberium/) values of the sets.

A theater with [continuous ground](/keys/hdartwork/#scope-client-settings) draws ploughed soil and stubble from ground pictures of their own, which take video memory only on maps with a tile of these sections. The stages that the terrain pack holds of these tiles do not come by chance as those of other tiles do: stage `2` shows within about 5 cells of tiberium, stage `1` within about 9 and stage `0` beyond, and they change with the tiberium during the game.

[Generated maps](/systems/map-generation/#farms) use the tiles by their numbers, so each has to hold what the table says. Corners and sides are those of a cell: north is the upper corner and the upper right side of the screen, and the others follow clockwise. An art file has to hold at least the tiles named here for its set to be used.

| Section | Tiles | Contents |
| --- | --- | --- |
| `[TileSet0160]`, `[TileSet0161]` | 21 | Ploughed soil with its rows along X and along Y |
| `[TileSet0162]`, `[TileSet0163]` | 21 | Stubble, likewise |
| `[TileSet0164]`, `[TileSet0165]` | 13 | A crop, likewise; its headland is ploughed soil |
| `[TileSet0166]`, `[TileSet0167]` | 13 | A field that was given up, likewise |
| `[TileSet0168]` | 32 | `1` to `18` farm tracks, `19` to `30` ditches, `31` and `32` a drowned hollow of 3 by 3 cells in rows along X and along Y |
| `[TileSet0169]` | 22 | Flooded beds between dykes |

| Tile of a field | Contents |
| --- | --- |
| `1` | The whole cell |
| `2` to `5` | A straight border; in the field lie the corners south and west, north and west, north and east, east and south |
| `6` to `9` | A corner of the field; in it lies the corner south, west, north, east |
| `10` to `13` | The same with all corners but the north, east, south, west one |
| `14` to `17` | The rows turn towards the east, south, west, north side |
| `18` to `21` | They turn at the border. With rows along X: border `2` turning east and west, then border `4` likewise. Along Y: border `5` turning south and north, then border `3` likewise |

| Tile of `[TileSet0168]` | Contents |
| --- | --- |
| `1`, `2` | A track along X, along Y |
| `3` to `6` | A bend that joins the sides north and west, north and east, east and south, south and west |
| `7` to `10` | An end, open to the east, west, south, north |
| `11` to `14` | A track along X with a branch to the south, to the north; along Y with one to the east, to the west |
| `15` to `18` | Where it meets a road on the north, east, south, west side |
| `19` to `28` | A ditch in the shapes `1` to `10` |
| `29`, `30` | A ditch along X, along Y in a pipe under a track |

The tiles `1` to `13` of the flooded beds are borders as in a field. `14` and `15` are a dyke within the bed along X and along Y, `16` and `17` the same with a sluice, `18` to `21` where such a dyke meets the border `5`, `3`, `2` and `4`, and `22` where two cross.

## Harbors

The 16 tiles of `[TileSet0170]` have the cells of straight pieces of [`ShorePieces`](/keys/shorepieces/) and act as those pieces: `1` to `12` as the pieces 4, 12, 20 and 28 in turn, `13` to `16` as the pieces 1, 9, 17 and 25, for water to the south, east, north and west of the land. The tiles of `[TileSet0171]` to `[TileSet0173]` stand in open water, which goes on round and below them. To units they are what their land types say.

No structure can be placed on any of these tiles, and none that goes on water on the water cells of a quay either. Ships and hover units use those cells like any others. No vehicle deploys into a structure there, no mine can be laid there, and no veins spread over them.

Tiles `2` to `16` of `[TileSet0171]` are the floor of a wharf. They belong one level above the water beside them. The GPU terrain renderer draws open water below them, with its waves and reflections, so their large pictures leave free what lies between the piles. Tile `1` is old piles without a floor and stands at the level of the water.

`terrain.hdp` can hold one more flat picture for each cell of such a floor, in the slots after the cells of the tile: slot `1` for a tile of one cell. It is what lies on the water below: shade, mirrored piles and foam. It is laid over the moving water of [continuous ground](/keys/hdartwork/#scope-client-settings), which keeps its waves and reflections, and is lit as the tile's own picture is. Its colors are multiplied by its alpha. If the first look of a tile has one, every further look needs its own, or that look is not used. A tile without one shows plain water below it. A slot past the cells of any other tile is not drawn.

Additional packs named `<stem>_<tag>.hdp` beside `terrain.hdp`, `motion.hdp`, `glow.hdp` and `glow_things.hdp` are loaded in sorted order after the base pack using the same container format. When a later shard supplies the same picture entry, the later shard overrides the earlier one. Files named `glow_things.hdp` and `glow_things_*.hdp` belong to terrain items and are never loaded as tile `glow` shards.

With HD ground sheets and sun shadows on, the renderer follows the height of the rock across the cap and the upright picture of a cliff. This applies to front faces of full-height cliffs, half-height cliffs and water cliffs. Where the cap fades into bare ground, the ground takes its own shadow. The tile's depth data still controls which picture appears in front.

## HD terrain joins

With HD ground sheets, `HD\Terrain\<suffix>\joins.txt` can choose a replacement picture for one tile slot from the four cells beside it. A road can taper into open ground at one placement and continue into a junction at another. The map keeps its tile numbers, heights and movement costs.

Use one whitespace-separated record per line, with uppercase picture names from the loaded terrain packs. A line beginning with `+` followed by a filename adds that picture to the group. Declare the group before using its members.

A rule starts with the replacement filename. Give the original filename and zero-based tile slot, then four more filename and slot pairs in map order `+X`, `+Y`, `-X`, `-Y`. Use `- 0` for a neighbor outside the group, including the map edge. All four pairs must match. The replacement uses the original slot and must supply the same parts and dimensions for that slot, including a ground picture.

Use `- 0` in the center position to span a clear cell that has no picture of its own. The replacement must have a flat 48 × 24 picture in slot zero without a raised part or ground map.

The example assumes that the terrain pack contains `TRACK01.TEM` with two slots and an end picture named `END01.TEM` for slot zero. Only the cell in the positive X direction continues the track.

```text title="HD/Terrain/TEM/joins.txt"
+ TRACK01.TEM
END01.TEM TRACK01.TEM 0 TRACK01.TEM 1 - 0 - 0 - 0
```

The renderer uses the usual pictures when no rule matches. A missing file, a file over 1 MiB, an unknown picture name, an incompatible replacement, a malformed record or a duplicate rule leaves the whole table unused.

## Tunnels

Each of the four sections from `[TileSet0115]` to `[TileSet0118]` holds the mouths of one kind of tunnel, four pieces in the order below. A mouth is as wide as what leads to it: two lanes for the road tunnel with the concrete portal (`0115`), one for the road tunnel in raw rock (`0116`) and the two for railways (`0117` and `0118`). A map joins two mouths by its `[Tubes]`, one for each lane and way.

| Piece | Cells with one lane | With two lanes | The mouth opens to |
| --- | --- | --- | --- |
| 1 | 2 by 3 | 2 by 4 | W |
| 2 | 3 by 2 | 4 by 2 | N |
| 3 | 3 by 3 | 3 by 4 | E |
| 4 | 3 by 3 | 4 by 3 | S |

A mouth takes the place of a straight run of full cliff, cell for cell, with one cell of rock on each side of its lanes. Pieces 1 and 2 leave the cliff closed, and their lanes go underground at its foot, behind the hill. The lanes of pieces 3 and 4 run on level ground through the cliff and one row into the hill, where the ground has to be flat. The corners beside the row in which the lanes end belong to no piece.

The section named by the set's [`SetName`](/keys/setname/) gives pieces 3 and 4 a roof, an animation that continues the hill over the lanes. The roofs of these sets are called `PTOPA03` to `PTOPD04`, with a letter for each set and the number of the piece. They need no entry in the rules. One without a section in `ART.INI` lies as the roofs of the other tunnels do.

In a tunnel of one lane, traffic moves in one direction at a time. A unit does not enter the lane between the rocks while another comes through from the other side, stands in the lane on its way out or goes in at the far mouth. It waits in the open, a few cells before the mouth so that those who come out get past, and looks for another way after a while. Trains do not wait.

The cells right before pieces 1 and 2 stay passable, although a cliff stands behind them. This holds for the first cell of each lane only. Where the cliff turns toward the viewer right beside the mouth, the second cell is closed, so let the cliff run straight for a few cells on both sides of a mouth, above all of a railway tunnel, since a train cannot go round.

Nothing can be built on a mouth or on the cells right before pieces 1 and 2. No unit deploys there, no mine is laid and no veins grow.

[Generated maps](/systems/map-generation/#tunnels) use the two road tunnels. Those for railways are for maps made by hand.

## Rock slopes

A rock slope is a cliff or a half cliff that has come down: fallen rock, earth and roots in the place of the sheer face. It stands for one plain piece, as a wall does. It has that piece's cells, heights and land types, so nothing drives up or down it, and whatever goes for a cliff goes for it. [Generated maps](/systems/map-generation/#rock-slopes) turn part of their cliffs into slopes, and a map can hold them where it likes. A generated map gets nothing of a set that lacks a piece, or of which a cell is not rock; a `[SLOPES] ERROR` line in the debug log then names the tile.

| Tiles | Stands for | What it is |
| --- | --- | --- |
| 1780 to 1819, 1860 to 1899 | The forty of [`CliffSet`](/keys/cliffset/), and of [`HalfCliffSet`](/keys/halfcliffset/), in their order | A slope |
| 1820 to 1827, 1900 to 1907 | Pieces 8, 18, 26 and 38, two each | An end of the slope, which goes on to W and E, N and S, W and E, N and S. Plain cliff follows on the other side |
| 1940 to 1951, 1952 to 1963 | None | A foot of one cell before a full slope, and before a half one |
| 1964 to 1967, 1968 to 1971 | None | Two cells of foot, two pieces along X and two along Y, for full and for half slopes |

A foot is rock on level ground, beside the low cells of a slope, and closes its cells. The twelve kinds, in their order:

| Kinds | The slope lies | The next foot lies |
| --- | --- | --- |
| 1 to 4 | N | W and E; E; W; nowhere |
| 5 to 8 | W | N and S; S; N; nowhere |
| 9 to 12 | N and W | E and S; E; S; nowhere |

The light sees a slope by its rock and not by the step of its cells. `[SlopeHeights]` says how high the rock stands, on a line for each tile number with one character for each slot of the tile, written as for [mountain blocks](#mountain-blocks). Here a height may lie below that of the cell. Without a line the rock of a full slope stands on level 3 at the rim and on level 1 at the bottom, that of a half slope on 2 and 1, and a foot is flat.

### Other kinds of slope

Slopes of grey gravel, of pale gravel, under forest and under low plants have three sets each, with the pieces of the rock slopes in the same order: 48 full, 48 half and 32 feet. All that is said of rock slopes goes for them, `[SlopeHeights]` included. A theater may have any of the kinds; one with an incomplete set does without that set on generated maps.

The artwork of a forest slope is its floor alone. The trees are TerrainTypes, as anywhere else. A slope stays closed when its trees are gone.

### Landslides

A landslide is one tile that takes the place of a straight stretch of cliff in a forest slope, 8 cells long for a cliff of four levels and 6 for a half cliff. The odd tiles of the set are full ones, the even tiles half ones. In `[TileSet0127]` a tile is 8 or 6 cells across and 6 down, in `[TileSet0137]` 6 across and 8 or 6 down. Counted away from the hill its six rows are:

| Row | Lies | Height | Land |
| --- | --- | --- | --- |
| 1 | Behind the rim | 4, or 2 for a half one | Rock where mud or trunks lie, else rough or no cell |
| 2 | On the rim | 4, or 2 | Rock |
| 3 | On the low cells of the cliff | 0 | Rock |
| 4 | Before them, where a slope has its feet | 0 | Rock; the two cells at either end may be rough or missing |
| 5 and 6 | Under the tongue | 0 | Rock where mud or trunks lie, else rough or no cell |

Rows 2 and 3 count as a cliff or a half cliff. No structure can be placed on any of the cells. A generated map does without a tile that is not made like this, and a `[SLOPES] ERROR` line names it.

### Trees on slopes

A cell of a slope has the height of its rim or of its bottom, and the ground painted there lies lower or higher. `[TreeLift]` says where a tree is drawn: on a line for each tile number of these sets, one whole number for each slot of the tile, with commas between them. It is the way up from the cell's own level to the painted ground in the middle of the cell, in pixels at normal size, from `-96` to `96`. An empty place or `-` is `0`. The tree, its shadow and its picture under the fog move together. This is for the picture alone: the game counts the tree at the height of the cell.

```ini title="PACIFNW.INI"
[TreeLift]
2407=-7,13      ; a straight full slope: 7 pixels down on the rim, 13 up at the bottom
```

## Stepped escarpments

A stepped escarpment is a cliff several cells wide: rock that comes down in steps of one level with level shelves between them. All its cells are rock, so nothing drives, walks or hovers onto one, although their ground slopes like any other. [Generated maps](/systems/map-generation/#stepped-escarpments) make them out of parts of their cliffs, and a map can hold them where it likes, as wide as it likes.

| Tiles | What it is |
| --- | --- |
| 2040 to 2059 | A step of one cell. The first tile has ramp type 1, the next 2 and so on to 18; the last two repeat 17 and 18 |
| 2060 to 2063 | An end of an escarpment before a cliff of four levels, two cells across and three along: before a face to the south with the steps to W and to E, before a face to the east with the steps to N and to S. Plain cliff follows on the other side |
| 2064 to 2067 | The same before a half cliff |
| 2068 to 2073 | An end of one cell in an inner corner of a cliff of four levels that runs diagonally. The high ground lies to N and W: steps to E, to W. It lies to W and S: steps to N, to S. It lies to N and E: steps to S, to N. Their ramp types are 16, 14, 15, 13, 13 and 15 |
| 2074 to 2079 | The same before a half cliff |
| 2120 and up | A shelf of level rock, one or two cells wide and high |

The low cells of an end come down from two levels to none along the cliff, so that they join the steps on one side and the ground before the plain cliff on the other. Which shelf lies where is drawn from all of the same size. The set must have at least one of each of the four sizes. A theater whose set of steps ends before 2079, or has another ramp type or land type in one of the tiles from 2068 on, gets escarpments that end on straight cliff alone.

The light and the shadows take a step for the slope its ramp type makes it.

## Undergrowth

`[Undergrowth]` lists [the plants](/systems/map-generation/#undergrowth) of generated Pacific Northwest maps, on lines numbered from `1` to `300`. Each has eight fields:

| Field | Value |
| --- | --- |
| Name | A TerrainType of the rules, at most 15 letters, digits and underscores |
| Kind | A word of your own, as short. A group is of one kind as far as the ground allows. `log` marks fallen logs, round which the plants with the place `log` stand |
| Ground | What it grows on: `clear`, `green`, `rough`, `sand`, `swamp` for a swamp pool and the banks of a creek, `dry` for the bed of a dry river |
| Where | `open`, `wood`, `bank`, `log`, `shore` or `tiberium` |
| Height | `1` to `200`: the height of its picture in pixels. The tallest plant stands in the middle of a group |
| Clump | `1` to `20`: how many plants its group has at most |
| Weight | `1` to `100`: how often it is taken, against the others that fit the place |
| Blocks | `yes` for a plant as solid as a tree, `no` for one infantry walk through. Two solid ones never stand side by side |

Ground and Where may name several, joined with `+`. The places mean:

| Where | Cells |
| --- | --- |
| `wood` | Within two cells of a tree |
| `bank` | Within two cells of a river, dry ones included, a lake, a pool or a creek; on a pool, its rim |
| `shore` | On a [beach](/systems/map-generation/#beaches-and-swamp-pools), within three cells of the water |
| `open` | None of the three above |
| `log` | Beside a plant of the kind `log` |
| `tiberium` | Within five cells of Tiberium |

Near Tiberium the generator takes the TerrainTypes whose names end in `TI` for a touched and `TC` for a changed plant, such as `PFERN01TC` for `PFERN01`, where the rules have them.

```ini title="PACIFNW.INI"
[Undergrowth]
1=PFERN01,fern,clear+green+rough,wood,24,9,11,no   ; the names are TerrainTypes
2=PFUNG06,log,green+rough+swamp,wood,12,1,5,yes
3=PWRAK01,wrack,sand,shore,12,5,8,no
```

## Low plants

`[GroundPlants]` lists low plants that are only drawn: they stand on open ground, under everything else, give no cover and block nothing. It holds up to 31 lines, each with a key of its own and four fields:

| Field | Value |
| --- | --- |
| Name | A picture in the `Sprites` folder of the HD art, at most 15 letters |
| Stage | `0` for a sound plant, `1` for one touched by Tiberium, `2` for a changed one |
| Ground | What it grows on: `clear`, `green`, `rough`, `mold`, `sand`, `dry` for the bed of a dry river, `swamp`, `earth`, or several joined with `:`. No cell counts as `earth` yet |
| Weight | `1` or more: how often it is taken, against the others that fit the place |

A cell takes up to three, in clusters with bare ground between: most on green, rough and mold ground and near trees, few on clear ground, sand and dry river beds. Cells with a road, open water, a slope, an overlay, a smudge, a structure or a creek have none. Within two cells of Tiberium most plants are of stage `2`, within five of stage `1`. They sway in the wind, keep the colors of the ground's light, and are absent with [`GrassBlades=no`](/keys/grassblades/#scope-client-settings) and with 8-bit art. A line that is not written this way is left out, and the debug log names it.

```ini title="PACIFNW.INI"
[GroundPlants]
0=PLOWG01,0,green:rough:mold,4     ; a sound plant
8=PLOWG09,1,green:rough:mold,4     ; the same, touched
16=PLOWG17,2,green:rough:mold,4    ; and changed
```

## Things beside the roads

`[Roadside]` lists [the things beside the roads](/systems/map-generation/#things-beside-the-roads) of generated maps, on lines numbered from `1` to `200`. Each has seven fields:

| Field | Value |
| --- | --- |
| Name | A TerrainType of the rules, at most 15 letters, digits and underscores |
| Kind | A word, as short. Things of one kind keep apart, and some kinds have a place of their own, listed below |
| Where | `paved`, `dirt`, `town`, `bridge`, `yard`, `shore` or `tiberium`, or several joined with `+` |
| Side | The side on which its road lies: `N`, `E`, `S` or `W`. `x` or `y` for a thing that needs a road along this axis on either side, `-` for one that stands anywhere |
| Most | `1` to `20`: how many stand in a row at most |
| Gap | `0` to `40`: the free cells between two of a row |
| Weight | `1` to `100`: how often it is taken, against the others that fit the place |

| Where | Cells |
| --- | --- |
| `paved`, `dirt` | Within two cells of such a road, footpaths counting as dirt, with no house within six cells |
| `town` | Within two cells of any road, with a house within six cells |
| `bridge` | Beside a road, within five cells of a bridge |
| `tiberium` | Beside a road, within five cells of tiberium |
| `yard` | Three or four cells off a dirt road |
| `shore` | On a sand or stony [beach](/systems/map-generation/#beaches-and-swamp-pools) |

The kinds `pole` and `lamp` stand in rows along the roads when Most is above `1`, but a `lamp` whose Where holds `dirt` makes no row: like the other kinds it stands beside its road alone, or with others up to Most. `rail` stands beside a drop, a shore or a bridge, with a `railend` at both ends of the run; each piece takes one cell, and a larger one is left out. `bench`, `phone`, `mail`, `hydrant`, `bin`, `cone`, `camp` and `car` also stand round the houses.

On a map with [symmetry](/keys/symmetry/) a thing around the houses or on a beach stands with all its copies or not at all. The roads are not copies of each other, so each side of the map gets things of its own beside them, and such a thing has copies only where they lie beside a road as well. The copy of a thing with a side is another line of the table, which names the side the copy needs and is the same in Kind, Where, Most, Gap and Weight. Without such a line neither stands there.

```ini title="PACIFNW.INI"
[Roadside]
1=PNWPOLE01,pole,paved+dirt,x,5,8,3   ; along roads from west to east, 8 free cells between two
2=PNWPOLE02,pole,paved+dirt,y,5,8,3   ; its copy for roads from north to south
3=PNWMAIL01,mail,dirt,S,1,0,4         ; its road lies to the south
4=PNWCAR12,car,tiberium,-,1,0,5
```

## Small towns

`[Town]` lists the buildings of [the small towns](/systems/map-generation/#small-towns) of generated maps, and those that stand alone, on lines numbered from `1` to `150`. Each has six fields:

| Field | Value |
| --- | --- |
| Name | A BuildingType of the rules, or a TerrainType for `yard`. At most 15 letters, digits and underscores |
| Kind | A word, as short. The same building with its front to another side has a line of its own with the same Kind |
| Front | The side of the map its front looks to: `N`, `E`, `S` or `W`, or `-` for a building without a front |
| Where | One of the places below, or several joined with `+` |
| Weight | `1` to `100`: how often it is taken, against the others that fit the lot |
| Most | `1` to `20`: how many of the Kind a town has, or a large map where the building stands alone |

| Where | Place |
| --- | --- |
| `main`, `side` | On the main street or on a side street |
| `corner` | On the main street, where a side street leaves it |
| `end` | The last one of the main street |
| `behind` | Behind the houses, off the streets |
| `shore` | Alone, with a lake or the sea at most two cells before its front |
| `cape` | Alone, with the sea on most sides, or over a cliff by the sea |
| `wood` | Alone, among trees, with a road or water within nine cells |
| `road` | Alone, with a road two or three cells before its front |
| `rim` | Alone, on high ground over a cliff |
| `yard` | A plant or stump beside the building in the wood |

On a map with [symmetry](/keys/symmetry/) the copy of a building is the line with the same Kind and Where whose front looks to the side the copy needs.

```ini title="PACIFNW.INI"
[Town]
1=PTSTORS,store,S,main,8,1            ; its front looks to the lower left of the screen
2=PTSTORE,store,E,main,8,1            ; the same store with its front to the lower right
3=PTHOUSS,house,S,main+side,10,5
4=CITY22,chapel,-,end,8,1
```

## The farms of generated maps

`[Farms]` lists the buildings and things of [the farms](/systems/map-generation/#farms) of generated maps. `PerMap` is how many farms a map has whose longer side is at most 180 cells, `0` to `3`, and `1` where it is left out. A map up to 260 cells gets twice as many and a larger one three times. The lines numbered from `1` to `150` have three fields:

| Field | Value |
| --- | --- |
| Name | A BuildingType of the rules for `barn`, `silo` and `house`, a TerrainType for the others. At most 15 letters, digits and underscores |
| Kind | One of the kinds below |
| Side | `N`, `E`, `S` or `W`, `x` or `y` for what lies along an axis, or `-` for what fits every way |

| Kind | Side | Place |
| --- | --- | --- |
| `barn`, `silo`, `house` | The side its front looks to, or `-` | In the yard. There is no farm without a barn |
| `tractor`, `plough`, `wagon`, `pipe` | `x`, `y`, `-` | On a field, along its rows |
| `bale`, `scarecrow` | `x`, `y`, `-` | On stubble, in the crop |
| `trough`, `muck` | `x`, `y`, `-` | Beside the barn |
| `fence`, `down`, `gate`, `hedge` | `x`, `y` | Round a field. `down` is a fence that has fallen |
| `end` | `N`, `E`, `S`, `W` | The last post of a fence toward that side |
| `corner` | `N`, `E`, `S`, `W` | Where two fences meet: `S` joins the sides north and east, `W` east and south, `N` south and west, `E` west and north |
| `pole` | `x`, `y` | In rows on a field of hops, on ground that was given up |
| `apple` | `-` | In an orchard, on every second cell |

Several lines with the same Kind and Side are taken in turn by chance. On a map with [symmetry](/keys/symmetry/) the copy of a building is the line in the same place among those of its Kind with the front that the copy needs, so the sides of every house come in the same order. A thing nobody should have to drive round, a fence above all, needs a TerrainType that occupies no part of its cell.

```ini title="PACIFNW.INI"
[Farms]
PerMap=1
1=PTBARNS,barn,S                      ; its front looks to the lower left of the screen
2=PTBARNE,barn,E
3=PTSILOS,silo,-
4=PNWFENX1,fence,x
5=PNWFENY1,fence,y
6=PNWFCOS,corner,S
```

## Harbors of generated maps

`[Harbors]` lists what lies in [the small harbors](/systems/map-generation/#harbors) of generated maps. A theater without the section has none.

| Key | Value |
| --- | --- |
| `Chance` | `0` to `100`: how many of a hundred harbors a map has room for are built. `70` without the key |
| `Cannery` | The Kind that canneries have in [`[Town]`](#small-towns). The wharf of a cannery is built before one of them |
| `1` to `80` | A boat, a shed or a thing, with the five fields below |

| Field | Value |
| --- | --- |
| Name | A TerrainType or a BuildingType of the rules. At most 15 letters, digits and underscores |
| Kind | A word, as short. The same thing turned to another side has a line of its own with the same Kind |
| Side | For a building the side of the map its front looks to, `N`, `E`, `S` or `W`, which in a harbor is the water. For a boat the axis it lies along, `x` or `y`. `-` for a thing that fits every way |
| Where | One of the places below, or several joined with `+` |
| Weight | `1` to `100`: how often it is taken, against the others that fit |

| Where | Place |
| --- | --- |
| `moored` | In the water beside a wharf or a float. A boat of two or three cells |
| `sunk` | In the water by itself. Three or four cells long |
| `beach` | On sand or level ground by the shore |
| `inland` | On level ground by the shore |
| `gear` | On a wharf, one cell |
| `crane` | At the edge of a wharf, one cell |
| `light` | At the end of a breakwater, one cell |
| `shed`, `ice` | Behind the quay, two cells long |
| `fuel` | Behind the beach, one cell |

A TerrainType in the water needs [`WaterBound=yes`](/keys/waterbound/#scope-terraintype). Its [`Foundation`](/keys/foundation/#scope-terraintype) says which cells it closes.

```ini title="PACIFNW.INI"
[Harbors]
Chance=70
Cannery=cannery
1=SEINEMX,seinem,x,moored,10          ; a boat along x
2=SEINEMY,seinem,y,moored,10          ; the same boat along y
3=PTNETSS,netshed,S,shed,10           ; a shed whose front looks to the water in the south
4=POTS,pots,-,gear,8
```

In all these sections a line that is not written this way is left out, and the debug log names it. A rail of more than one cell is named there when a map is generated. A plant, a thing or a building the rules do not know is left out without a message.

## Sounds of the land

[`EnvFlora`](/keys/envflora/#scope-tile-controls) in `[Ambience]` names the terrain types of the theater that the [ambient sounds](/systems/audio-options/#ambient-layer) treat as Tiberium flora.

```ini title="PACIFNW.INI"
[Ambience]
EnvFlora=PVENT,PFUNG   ; every TerrainType whose name begins with one of these
```

## Movement of HD plants

`[Motion]` says how the HD pictures of TerrainTypes move in this theater. A line names a type and gives it one of the ways of [`Motion`](/keys/motion/) and, after a comma, the strength in percent as in [`MotionAmount`](/keys/motionamount/), `100` when omitted. It counts instead of the type's own keys while the theater is loaded, for any TerrainType. A line that names no way is left out, and the debug log names it.

```ini title="PACIFNW.INI"
[Motion]
TREE11=sway,70
TREE11TC=writhe,45
TREE12=none
TREE12TC=breathe,70
```
