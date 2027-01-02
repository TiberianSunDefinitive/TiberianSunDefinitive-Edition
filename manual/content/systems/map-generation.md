---
title: Random map generation
summary: "Builds a playable map out of a map seed's twenty settings through a fixed sequence of passes."
category: maps-scenarios
keys:
  - Accessibility
  - BeachPieceSet
  - Biome
  - CliffRamps
  - Description
  - DirtRoadCurve
  - DirtRoadJunction
  - DirtRoadSlopes
  - DryRiverSet
  - DryShoreSet
  - Height
  - Ice1Set
  - Ice2Set
  - Ice3Set
  - IceShoreSet
  - IonAmbient
  - IonBlue
  - IonGreen
  - IonGround
  - IonLevel
  - IonRed
  - MountainSet
  - NumPlayers
  - PavedRoadEnds
  - PavedRoadSlopes
  - PavedRoads
  - RegionSize
  - RequiredForRMG
  - Ruggedness
  - Seed
  - SwampPatchSet
  - Tiberium
  - TiberiumLayout
  - TiberiumWildlife
  - Time
  - UrbanPresence
  - UseBlueTiberium
  - UseIonStorms
  - UseTransitions
  - Vegetation
  - VeinholeMonsters
  - WaterAmount
  - WaterSet
  - Width
related:
  - type: format
    id: map-seed
  - type: format
    id: theater-control
  - type: system
    id: ion-storms
  - type: system
    id: tiberium
  - type: system
    id: veins
  - type: system
    id: crates
---

A map seed is not a map. It carries no cells, no tiles and no waypoints — only twenty settings, out of which the generator lays down terrain, water, cliffs, roads, buildings, tiberium and one starting position per player. [Map seed files](/formats/map-seed/) owns the file itself: how it is recognized, what its one section is called, and why the two size settings are indices rather than cell counts. This page owns what happens once it has been read.

Two things govern everything below. The passes run in one fixed order and each consults a known handful of the twenty settings, so a setting that appears to do nothing is usually a setting whose pass this particular seed never reaches. And every random choice made anywhere in generation comes from one sequence started from [`Seed`](/keys/seed/), so two maps built from identical settings come out identical cell for cell, and altering any setting that changes how many draws an earlier pass makes changes everything after it too.

## The dialog path and the scenario path

A seed reaches the generator by two routes that share the range check and the passes and nothing else. The table sets both out; the column that matters most is the last one, because the map a player fights on is never the map the dialog built.

| Route | How the settings arrive | What is generated |
| --- | --- | --- |
| The map generator dialog | Taken off the dialog controls, rolled by its randomize button, or loaded from a saved seed and written back into the controls. All three of those actions hold every setting inside its legal range | A preview. The previous scenario is torn down first — its objects, houses, theater and tile artwork — and rebuilt around the new map, and a thumbnail is drawn from the result |
| Starting a scenario whose filename ends `.SED` | Read straight out of the file's `[RandomMap]` section, over whatever the generator's settings currently hold, and then held inside its legal range | The map that is played. It is generated into the scenario already being loaded, with no teardown |

Accepting the dialog does not hand its map to the game. It writes the settings out to `RandMap.Sed` and registers that file in the scenario list; the lobby then starts `RandMap.Sed` as a scenario, and the second route builds the map over again from the same settings. The preview exists to be looked at, and is discarded.

The file extension carries weight beyond the generator, too. Recognizing `.SED` marks the scenario as a generated one for the rest of the load, which is what keeps a tile set marked [`RequiredForRMG=yes`](/keys/requiredforrmg/) resident when the loader trims artwork no cell is using yet.

On both routes a value outside its range becomes the nearer limit. Only a [`Seed`](/keys/seed/) of `-1` is kept where a scenario starts from the file. A tournament territory narrows some of the ranges further, and a value outside one of those becomes the middle of it. Nor is Pacific Northwest changed into another biome there: where [its theater](/formats/theater-control/) is not installed the game refuses to start the map.

## Sizing and the blank map

The first pass turns the seed into a blank scenario for the rest of them to work on.

The playable area is measured first. [`NumPlayers`](/keys/numplayers/#scope-random-map-generation) picks a row of minimum and maximum figures and [`Width`](/keys/width/#scope-random-map-generation) and [`Height`](/keys/height/#scope-random-map-generation) each interpolate within that row, up to index `3`; the indices above it name a fixed side instead. The figures are on the [map seed](/formats/map-seed/) page. The playfield is then written four cells wider and twelve taller, with the playable area inset two columns and five rows inside it, so the border a generated map carries is fixed and is not a function of any setting.

[`Biome`](/keys/biome/) chooses the theater — tundra and taiga build in snow, temperate, desert and mutated in temperate, and Pacific Northwest in its own — along with the fill terrain and a light scale for that theater, and is written to `[RandomMap] Biome=` in the generated scenario so `Biome=4` preserves its Mutated environment identity and `Biome=5` its Pacific Northwest one. [`Time`](/keys/time/) chooses the hour's ambient level. Those, the playfield, the playable area and a starting ground level of 4 are written into a scenario held in memory, which the scenario route then reads back as though it were a map file. What comes out is a map every cell of which is clear ground at one height, with a per-cell working grid allocated beside it to hold the region numbers, heights and ground-cover chances the later passes accumulate.

Two settings pull outside material in at this point, both of them before a single cell of terrain is placed:

- [`UseTransitions=yes`](/keys/usetransitions/) loads the settings file belonging to the hour — `MORNING.INI`, `DAY.INI`, `DUSK.INI` or `NIGHT.INI` — and registers its trigger types and tag types.
- [`UseIonStorms=yes`](/keys/useionstorms/) loads `ION.INI`, applies its `[General]` section over the loaded rules, takes [`IonAmbient`](/keys/ionambient/#scope-random-map-generation), [`IonRed`](/keys/ionred/#scope-random-map-generation), [`IonGreen`](/keys/iongreen/#scope-random-map-generation), [`IonBlue`](/keys/ionblue/#scope-random-map-generation), [`IonGround`](/keys/ionground/#scope-random-map-generation) and [`IonLevel`](/keys/ionlevel/#scope-random-map-generation) from its `[Lighting]` section, and registers its trigger types and tag types. [Ion storms](/systems/ion-storms/#random-maps) covers what those triggers then do. On a Pacific Northwest map the first four of those values give way to [the storm light of the theater](/systems/ion-storms/#the-storm-light-of-the-pacific-northwest), which every map of that biome carries, with or without this setting.

One draw is also made here rather than in the pass that uses it: whether this map's rivers may end in a waterfall is rolled once, at one chance in four, or one in two on the Pacific Northwest biome, and holds for the whole map.

:::caution[The snow theater's light cut does not reach the level an ion storm restores]
The ambient level written into the map is the hour's level cut by a quarter in the snow theater, and that is the level a generated map is lit at. The generator separately records the hour's level *without* that cut as the scenario's base ambient light, and that is the value the end of an ion storm restores the map to. On a tundra or taiga map carrying `UseIonStorms=yes`, the first storm to pass therefore leaves the map permanently brighter than it began.
:::

## Huge, Gigantic and Colossal maps

Three steps follow Extra large in the generator's width and height lists. They give the playable side outright, whatever the player count:

| Step | Index | Playable side | Square map's width and height, added |
| --- | --- | --- | --- |
| Huge | `4` | 230 | 476 |
| Gigantic | `5` | 350 | 716 |
| Colossal | `6` | 480 | 976 |

This build offers Huge and Gigantic. Colossal is held back because a match on it with seven computer players is still too heavy. A step is also offered only when a map with both sides set to it fits the cell grid of the build and the limit of 999 for width and height together. A seed file that asks for a step the build does not offer gets the largest one it does. The randomize button and the World Domination Tour keep to the first four steps.

A map with either side on one of these steps is a large map, and it differs from the smaller ones in three ways.

- Counts grow with the playable area. A count made for 175 by 175 cells is multiplied by the area and divided by 30,625, then rounded: the Tiberium fields and the total Tiberium, the settlements, the tech structures and how many of one role there may be, the veinholes, the most half plateaus and the most elevated bridges. The attempts allowed for each grow with them. A map of 30,625 cells or fewer keeps the plain counts. With fewer than eight players a large map also gets Tiberium and fields for half of the missing ones, away from the starts.
- Its water is spread out. A map of 230, 350 or 480 cells a side tries for two, three or four rivers and two, four or eight lakes, and the lakes share the water one lake would have had. A river's chance to end in a lake falls as the side grows, so it reaches as far across the map as on a small one. After a river with a waterfall no other river follows. A Pacific Northwest map keeps to one river at every size, since its river belongs to the sea, and gets the lakes of its size.
- The mean size of a paved district is held to at most 2,000 cells. It is otherwise a fifteenth of the playable area, which on a large map can come out far past the largest district there may be.

## Placement rules

On a map of any size, a World Domination battlefield included, the passes keep to these rules.

- Start points come from land that is open and reachable, judged by all of the ground of a region instead of one cell of it. At first two starts stay half a side apart, where a side is that of the square each player would have to themselves; the distance falls to a quarter of a side over ten attempts.
- Ground no vehicle can reach is joined to the rest by a ramp or a bridge. A map is laid out again from the next derived seed when a start is on such land, when more than 8% of the land is out of reach, or when it keeps [too much bare ground](#bare-places). A building counts as closed ground in this, a bridge repair hut in a narrow passage too. There are five terrains at most. When every start is joined, a map of 350 cells a side tries three, and one of 480 three for its land and two for bare ground. A terrain without such a fault is taken at once. When there is none, the best one is built: starts joined to the main land come first, then the least land out of reach where that is more than 8%, then the least bare ground, then the earlier terrain. A terrain refused for its land before its starts were placed gets them when it is built as the best one; if one of them turns out cut off, the next best terrain is built. A map with a start cut off is therefore built only when every terrain it tried has one or has no room for the starts.
- A tech structure, a piece of the yard around an old war factory or an elevated bridge that would shut the way between two pieces of land is left out.
- Every player gets a Tiberium field at the start, and a start with less Tiberium within reach by road than 60% of the best one gets more.
- On a mirrored map the Tiberium fields, their trees, the dirt roads and the towns with their roads are the same on every part of the map, but for single Tiberium cells. A road piece is laid on every part or on none.
- Towns, houses and pavement keep off the ground around the starts, houses stand on neither Tiberium nor roads, and village bridges stay at least 12 cells apart with both ends inside the playable area.
- Veinholes stand at least 25 cells from every start, or 16 when the map is crowded.
- `UrbanPresence` has a say over its whole range, on snow maps and on mirrored ones as well.
- A Tiberium field gets up to four creatures, in proportion to `TiberiumWildlife`.

## The passes in order

The table lists every pass in the order it runs, with the settings each one consults. Two things are worth reading off it. The hills are raised late — after the tiberium, the towns and the roads are already down rather than before them — so the ground those passes chose is not quite the ground that ends up beneath them. And [`Description`](/keys/description/#scope-random-map-generation) appears nowhere: it is the one assignment of the twenty that no pass reads.

| Pass | Settings it reads |
| --- | --- |
| Sizing and the blank map | `NumPlayers`, `Width`, `Height`, `Biome`, `Time`, `UseTransitions`, `UseIonStorms` |
| Water | `WaterAmount`, `Biome` |
| Ice smoothing | `Biome` |
| Regions, cliffs and ramps | `RegionSize`, `Accessibility`, `Biome` |
| Dry river beds | `Biome` |
| Start points and the layout spread | `NumPlayers`, `TiberiumLayout` |
| Mountains | `RegionSize` |
| Veinholes | `VeinholeMonsters`, `Biome` |
| Tiberium | `Tiberium`, `NumPlayers`, `UseBlueTiberium`, `TiberiumWildlife` |
| Settlements | `UrbanPresence`, `Biome` |
| Tech structures | `UseTechStructures`, `TechStructures`, `NumPlayers` |
| Half plateaus | `RegionSize`, `Accessibility`, `NumPlayers` |
| Buildings that stand alone | `UrbanPresence` |
| Ways and walls | `Width`, `Height` |
| Harbors | `UrbanPresence`, `Width`, `Height` |
| Farms | `UrbanPresence`, `Width`, `Height` |
| Tunnels | `Width`, `Height` |
| Hills | `Ruggedness` |
| Beaches and swamp pools | `WaterAmount`, `Vegetation`, `Biome`, `Width`, `Height` |
| Ground cover | `Vegetation`, `Biome`, `Width`, `Height` |
| Creeks | `WaterAmount`, `Width`, `Height` |
| Things beside the roads | `UrbanPresence` |
| Undergrowth | `Vegetation`, `Biome` |
| Xeno-plants | `Biome` |

Most of those passes can be skipped outright, and nearly every condition that skips one is the biome. The table below gives each condition, so a reader whose setting appears to do nothing can check first whether its pass ran at all.

| Pass or branch | Runs only when |
| --- | --- |
| The water pass as a whole | [`WaterAmount`](/keys/wateramount/) is above `0` |
| The river within it | `WaterAmount` is above `20`, and the biome is not desert |
| The sea within it | The biome is Pacific Northwest and `WaterAmount` is at least `50`; one such map in two has it |
| The arctic lake and river, which lay ice | The biome is tundra — taiga uses the ordinary ones |
| Ice smoothing | The biome is tundra |
| Region splitting, which is where a generated map's cliffs come from | The biome is **not** tundra |
| Dry river beds | The biome is Pacific Northwest and the theater holds both [`DryShoreSet`](/keys/dryshoreset/) and [`DryRiverSet`](/keys/dryriverset/); one river in three is dry |
| Mountains | [`RegionSize`](/keys/regionsize/) is above `0`, and the theater holds a [`MountainSet`](/keys/mountainset/) with a `[Mountains]` section |
| Their sea cliffs and waterfalls | The biome is Pacific Northwest |
| Veinholes | The theater is temperate or Pacific Northwest, so never on tundra or taiga |
| Creatures in a tiberium field | The Firestorm addon is present, and the field is not one of the start-point fields |
| Urban areas | The biome is temperate, desert or mutated |
| Rural settlements | On every biome; the only kind on tundra and taiga |
| Small towns and the buildings that stand alone | [`UrbanPresence`](/keys/urbanpresence/) buys a settlement, and the theater holds a `[Town]` section |
| Farms | [`UrbanPresence`](/keys/urbanpresence/) is above `0`, and the theater holds the sets `[TileSet0160]` to `[TileSet0168]` whole and a `[Farms]` section with a barn |
| Mold growths | The biome is mutated |
| Crystal growths | The biome is mutated, or it is Pacific Northwest and the Firestorm addon is present |
| Half plateaus | [`RegionSize`](/keys/regionsize/) is above `0`, and the theater holds both half cliff sets whole |
| Ways and walls | The theater holds the [road sets](/formats/theater-control/) `[TileSet0104]` and `[TileSet0105]`; the ways along the sea need `[TileSet0108]` or `[TileSet0111]`, the walls and the roads along half cliffs `[TileSet0109]` |
| Harbors | `UrbanPresence` is above `0`, and the theater holds a `[Harbors]` section and the sets `[TileSet0108]` and `[TileSet0170]` to `[TileSet0173]` whole |
| The hill height walk | [`Ruggedness`](/keys/ruggedness/) is at least `2` |
| Beaches and swamp pools | The biome is Pacific Northwest |
| Creeks | The biome is Pacific Northwest and the theater holds the [creek set](/formats/theater-control/#creeks) `[TileSet0106]`; the small bridges need `[TileSet0110]` |
| Things beside the roads | The theater holds a `[Roadside]` section |
| Undergrowth | The biome is Pacific Northwest and the theater holds an `[Undergrowth]` section. The plants need a `Vegetation` above `0`, the change of the trees does not |
| Xeno-plants | The biome is temperate, desert, mutated or Pacific Northwest, and the rules hold an `[XenoFlora]` section |

## Water

The water pass spends a budget rather than filling a proportion. The budget is [`WaterAmount`](/keys/wateramount/) multiplied by the playable area and by a factor chosen per biome, the largest on Pacific Northwest and the smallest on desert, with a hundred cells added on top, and the lake and river routines spend against it and stop when it runs out.

A river is attempted first, up to ten times, and only on a wet enough map that is not desert; a lake follows, also up to ten times. Tundra uses arctic variants of both, which lay ice rather than open water and are what the ice smoothing pass afterwards has to blend into the ground around them; taiga, though it is also a snow-theater map, gets the ordinary lake and river and no ice at all. A Pacific Northwest map that holds no water after both, a dry river not counted, starts its waters again, up to twelve times. On the mutated biome up to two stretches of a lake are then soured into swamp. Both routines read the theater's [`WaterSet`](/keys/waterset/) to decide what already counts as water, and a river that reaches a drop in height may finish in a waterfall where the once-per-map roll allowed one.

The pass leaves the map's water recorded as regions in the working grid rather than as loose cells, which is what lets the next pass treat a lake as a single object and span it with bridges.

### The sea and dry rivers of the Pacific Northwest

On this biome the pass settles what waters the map has before it lays any:

| Water | Condition | Chance |
| --- | --- | --- |
| Open sea along one edge of the map | `WaterAmount` is at least `50` | One in two |
| Open sea along the next edge as well | The map has a sea and no [symmetry](/keys/symmetry/) | Three in ten |
| A river | `WaterAmount` is above `20` | Certain without a sea, four in five with one |
| No water in that river | The theater holds `DryShoreSet` and `DryRiverSet` | One in three |

The sea comes first. Its coast runs in bays and headlands, on average 12 percent of the playable area's width or height from the edge at a `WaterAmount` of `50` and 22 percent at `100`, or about two thirds of that when two sides are sea. On a symmetric map the opposite edge gets the mirrored sea. A river with water is drawn inland from the sea, unless it begins at a waterfall in [a mountain range](#mountains). One drawn from the sea has no waterfall on its way, as a waterfall raises all the water before it. A dry one is drawn from an edge without sea and ends a few cells before any other water. It has no waterfall and no lake at its head.

A dry river is laid as water with ordinary shores, and every pass up to the cliffs treats it so. Then all its tiles are exchanged for those of the two dry sets, and ground units cross its banks and bed wherever the artwork is not rock. A river that holds a tile without a dry twin keeps its water as a whole.

## Regions, cliffs and ramps

A **region** here is a group of connected cells that the generator holds at one ground height. The pass builds them in three stages.

The water just laid becomes regions of its own first, each grown four rings outward and allowed to absorb the ground it reaches. Everything left over is then carved into land regions. Finally, any dry region larger than the limit [`RegionSize`](/keys/regionsize/) sets is split in two with one half moved to a new height, and the splitting repeats until nothing oversized is left. The limit is half as large on the Pacific Northwest biome. The cliff faces of a generated map are a by-product of that last stage — nothing places a cliff directly — and the stage is skipped altogether on tundra, which is why the setting changes nothing there.

Once the heights have settled, every region works out which regions it borders and connects itself to them. A water region spans itself with bridges to the dry land on either side, and only where both sides stand at the water's own height. A river that is to be dry gets one in three of those bridges, as units can cross its bed. A dry region instead carves ramps down to each lower neighbor: one ramp is always asked for, and [`Accessibility`](/keys/accessibility/) is the chance, rolled once per pair, that the pair asks for one or two more. The artwork comes from the theater, and the roles that describe rock face — [`CliffRamps`](/keys/clifframps/) among them — are what tell the generator which tiles it must not build over while it works.

## Start points and the layout spread

The start points are chosen only now, out of the finished terrain, and they are chosen together with the tiberium field sites.

On a map of the first four size steps, fifteen candidate cells per player are gathered from the large regions of which enough ground is reachable, each candidate needing a ten-by-ten block that a paved road could be laid in and a position at least four cells inside the playable area. The most widely separated of those candidates are then picked out as a single spread, with cells lying in different regions treated as further apart than they are so that the picks favor separate pieces of ground. The first [`NumPlayers`](/keys/numplayers/#scope-random-map-generation) cells of that spread become the start waypoints; what remains of it is the tiberium layout, and [`TiberiumLayout`](/keys/tiberiumlayout/) is what decided how long the spread was to begin with.

Each start point then has to flood exactly four hundred clear cells around itself. Every cell that flood reaches is marked **protected** — a per-cell flag the later placement passes avoid, which is what keeps towns, veinholes and ground cover out of a player's opening room. If any player's flood runs dry short of four hundred, the whole selection is thrown away and made again from the next state of the random sequence, with the terrain kept as it stands. At most twenty selections are made on one terrain. Where none of them fits, the map is laid out again on fresh terrain, up to four times, and after that it does not load.

## Mountains

A mountain is a mass of rock that no ground unit crosses. The pass builds mountains from the blocks of the theater's [`[Mountains]`](/formats/theater-control/#mountain-blocks) section. It runs before anything else takes ground, so all that follows goes round them, and it draws from a random stream of its own.

A **range** is a row of 24 to 48 cells that turns aside and back. [`RegionSize`](/keys/regionsize/) and the size of the map give the number wanted: at `40` one for about 11,000 cells, at least one and at most six, and at `100` twice as many. A crowded map gets fewer. Two in three run along the edge of the map or come in from it. The third lies between two neighboring start points, in two halves with a pass of 8 to 12 cells between them; one pass in three holds a landslide units can cross. Smaller rocks lie at the ends of the ranges and round single peaks in the open.

A mountain needs bare ground of one height, at least 14 cells from every start point, 8 from the middle of every tiberium field and, for a range, 6 from the next one. Before the ranges are laid, the pass looks whether every start point can still reach all the others, and every tiberium field the start point nearest to it. Where one cannot, blocks are taken out until it can, and a range that loses all of them is tried once more elsewhere. A single rock is left out where it would close a way.

On a Pacific Northwest map up to three ranges stand with one foot in the sea and one in a large lake, and one river with water in two may begin at a waterfall in a range. Their place is settled while the water is laid: the coast is straightened for them, start points keep away, and ramps are laid elsewhere where they can be. With [symmetry](/keys/symmetry/) such a range is built with all its copies or not at all, and every copy of the river begins at a waterfall. Rocks stand in the open water where ships can still pass.

With the Firestorm addon up to one block in eight is overgrown with crystals or has liquid tiberium running down, at least 20 cells from every start point. On a Pacific Northwest map a patch of crystal ground grows before it. A lone rock with crystals stands only beside an overgrown block, and a map has at most one.

## Land beyond the playable area

A Pacific Northwest map goes on beyond its playable area, and the view shows part of that land ([`EdgeScenery`](/keys/edgescenery/#scope-scenarios)). Its playfield has nine cells more than the playable area on the left and on the right, sixteen above and twelve below. A map close to the largest size has less. Every other environment keeps the two, five and seven cells it has always had, and its maps are the same as before.

No start point, tiberium, crate, town, bridge or lone building lies out there. Water and roads may run out of the playable area; a river must cross the playable area itself, and a road ends in the woods or behind the mountains.

| Side | What stands there |
| --- | --- |
| Top | Ranges along nearly the whole side, with their feet up to two rows behind the edge, and giants and massifs between them |
| Left and right | The same, in more broken rows |
| Upper corners | A giant in seven of ten, else a massif |
| Bottom | Forest and low rocks only: nothing there may cover ground units can reach |
| Open sea | Rock stacks, one to three together |

The mountains are planned before the land is split into regions, so their ground stays level, and they are built before the ranges inside. They come from the same [`[Mountains]`](/formats/theater-control/#mountain-blocks) blocks and from those of the kind `giant`, of which a map uses at most four different ones. A straight block may be overgrown or have liquid tiberium running down, at most twice a map. The generator setting for cliffs does not remove them.

The woods between them are half as thick again as inside, thickest in the first three rows; behind those there is a glade in one place of four. All of this draws from random streams of its own. On a symmetric map the water and the hills are mirrored, the mountains and woods beyond the edge are not.

## Veinholes and tiberium

Two placement passes follow, in this order.

**Veinholes.** [`VeinholeMonsters`](/keys/veinholemonsters/) monsters are asked for (more on a [large map](/systems/map-generation/#huge-gigantic-and-colossal-maps)), with at most two hundred attempts made in total, so a crowded map simply ends up with fewer of them. Each attempt draws a cell and accepts it only when all of these hold, in this order:

1. The five-by-five block centered on the cell, and the ring of cells around that block, lie within the playable area.
2. **All of:**
   - no cell of the block is protected ground;
   - every cell of the block is clear tile, stands at the block's own height, and carries no overlay.
3. The [veinhole placement test](/systems/veins/#placement) accepts the cell.

An accepted cell takes the veinhole overlay, its eight neighbors take the dummy overlay, and the border of the block is given a starting ring of veins.

**Tiberium.** Every cell of the layout spread is grown into a field, and then each player is given a compensating field at their own start point. That field's size is the difference between the player's mean distance to the layout sites and the smallest such mean among all the players, multiplied by fifteen, plus a flat five hundred — so the player sitting farthest from the map's tiberium gets the largest field on their doorstep and the closest player gets the bare five hundred. [`Tiberium`](/keys/tiberium/#scope-random-map-generation) sizes the layout fields and [`TiberiumLayout`](/keys/tiberiumlayout/) counts them.

A field grows outward from its site over open ground and the bed of a dry river, thickening tiberium already there rather than overwriting it, and starts over from its origin up to ten times if the growth stalls early. Which overlay set it grows is settled per field: with [`UseBlueTiberium`](/keys/usebluetiberium/) clear every field grows the first set, and with it set each layout field is rolled for separately. The start-point fields are handled differently — one roll covers all of them, so every player's opening field grows the same set as every other player's, and that same roll also decides whether a tiberium tree is planted at the heart of each.

:::danger[A field's creature budget is either nothing or more than it can spend]
[`TiberiumWildlife`](/keys/tiberiumwildlife/) scales a budget drawn once per field from five outcomes. Two of the five were meant to come out negative and be discarded, but the subtraction runs in unsigned arithmetic and wraps them to about four thousand million instead. At the `30` the map generator dialog's check box writes, the three surviving outcomes truncate to no creatures at all while the two wrapped ones scale to something above a thousand million — a budget no field can exhaust, which goes on turning a creature loose at intervals for as long as the field keeps growing. A field therefore gets either nothing or a stream, and the one or two creatures the draw was shaped to give never occur. That is not the same as nothing ever being placed: a map built at the check box's figure does carry creatures, on roughly two of its spread fields in five.
:::

## Settlements

On Tokyo maps, the generator fills city blocks in several passes and reserves routes along the avenues. Larger maps allow more buildings. Regenerating a map from the same seed can give a denser layout than earlier versions.

[`UrbanPresence`](/keys/urbanpresence/) buys different things on different biomes. Tundra, taiga and Pacific Northwest get rural settlements: a dirt road junction on open unprotected ground, a handful of civilian buildings along the roads grown from it, and a few civilian vehicles. On temperate, desert and mutated each settlement is rolled for on its own: with a chance of `UrbanPresence` in a hundred it is an urban area, and otherwise a rural settlement. An urban area is a paved district flood-filled outward from a cell, with its own road network, buildings, traffic and a pavement blend around the edge. Both branches give up after ten attempts however many were asked for, or more on a [large map](/systems/map-generation/#huge-gigantic-and-colossal-maps), and the key page covers what that ceiling does to the range.

Both draw their road pieces from the theater. The rural branch works from a library counted off [`DirtRoadCurve`](/keys/dirtroadcurve/) and opens each network on a shape from [`DirtRoadJunction`](/keys/dirtroadjunction/), and under Definitive rules (`YRPARITY.INI`) spans water crossings up to twelve cells wide with narrower 2-lane wood low bridges (`NLOBRDG`) paired with straight `DROADS` approaches and `CABHUT` repair huts; the urban branch lays numbered pieces counted off [`PavedRoads`](/keys/pavedroads/) and caps each run with a piece from [`PavedRoadEnds`](/keys/pavedroadends/). Neither branch ever selects a ramp piece, which is why [`DirtRoadSlopes`](/keys/dirtroadslopes/) and [`PavedRoadSlopes`](/keys/pavedroadslopes/) are inert and a generated road stops at a slope rather than climbing it.

### Small towns

In a theater with a [`[Town]`](/formats/theater-control/#small-towns) section the first settlement of a map becomes a small town where one finds room, and about one in three of the others does. The rest are rural settlements.

A town has a main street of two lanes, 12 to 26 cells long and straight or with one bend, and one or two side streets of one lane. The houses stand along both sides of the streets, one free cell off them and with their fronts towards them. Between two of them lie at most two cells or an empty lot, and no two of a kind stand side by side. A town has 8 to 16 buildings, more on a large map and with a high [`UrbanPresence`](/keys/urbanpresence/). The section says which of them stand on the main street, on the side streets, at a corner, at the end and behind the others.

A town is built on plain, level ground, at least 15 cells from every start point, 5 from tiberium and 6 from a bridge, and by still water where it can. No building of it closes a way. The hills leave its ground level, no dirt road of another settlement runs through it, and no tree grows in its gardens. Where a dirt road lies within 35 cells of an end of the main street, the street goes on to it, unless that takes a long way round.

The buildings that stand alone follow before the hills, which leave their ground level: on a cape, by the water, in a wood and over a cliff. The one beside a road comes once the beaches and pools are laid. Each kind stands at most once on a map, or as often as its line says on a map of 40000 cells or more. `UrbanPresence` sets the chance of each, 60 to 100 percent, and one is left out where no place fits it. Trees and stumps close round the one in the wood.

With [symmetry](/keys/symmetry/) a town and a building that stands alone have their copies on every side of the map, each turned with its side. A kind that has no building with its front to one of the sides that this needs is left out on all of them, and the numbers count for one side.

All of this belongs to the neutral house and draws from a random stream of its own. A theater without the section gets the maps it got before.

### Farms

In a theater with a [`[Farms]`](/formats/theater-control/#the-farms-of-generated-maps) section an abandoned farm lies beside a road where one finds room. A map up to 180 cells long has at most one, one up to 260 cells two and a larger one three, times the `PerMap` of the section. Many maps have none, for a farm needs a road with a wide stretch of level meadow beside it.

A track of 12 to 20 cells leads straight off the road. The yard lies at its beginning: a house near the road, a barn behind it with its front to the track, and a silo. On both sides of the track lie two to six fields of 5 to 10 cells a side, with one cell of meadow between a field and the track and two between fields. They are ploughed soil, stubble, a crop gone wild and ground that was given up, none of them twice before each has come once, and on some farms a flooded bed, hops or an orchard besides. The rows of the first two run different ways. At both ends of the rows of a field that is still worked lies a strip ploughed the other way, one field in three has a corner cut off, and one ploughed field in three holds a drowned hollow. A field near the road can have a ditch, which passes under the track in a pipe. Fences and hedges with a gate stand on one or two sides of most fields, at most 45 cells a farm, and up to 25 things were left behind.

Where no farm of that size finds room, one with a track of 7 cells or more and a single field is taken. If there is still none on the map, the farms may come within 2 cells of other buildings, as in the suburbs of Tokyo.

The ground of a farm is plain, level and bare, at least 15 cells from every start point, 7 from a tree that makes tiberium, 5 from tiberium and from the foot of a cliff, 3 from water, and 6 from other buildings and from bridges. Its fields, tracks and ditches are clear ground: units cross them and structures can be built on them. No building and no apple tree of a farm closes a way, and what else stands there stops nobody if its TerrainType occupies nothing. The hills leave the ground of a farm level, and no road, creek, tree or undergrowth comes on to it.

With [symmetry](/keys/symmetry/) a farm has its copy on every side of the map, turned with the side, or there is none, and the number counts for all sides together, with one for each side at least. The farms draw from a random stream of their own, and a theater without the section gets the maps it got before.

## Tech structures

A pass after the settlements places neutral tech structures for engineers to capture, when `UseTechStructures=yes`. Settlements never place them: the building pools for towns and rural settlements skip every tech type and bridge repair hut, so a settlement's buildings are all ordinary civilian ones.

The pool is built from the rules' flags, not from names. A building type qualifies when it is `Capturable=yes` and is a `TechBuilding=yes`, `Hospital=yes`, `Armory=yes`, `GrantsVeterancy=` or income (`ProduceCashAmount=` above 0) type, so a new tech type needs only those keys. The Definitive rules load `TSPIKE.INI` after `YRPARITY.INI`, so the Tiberium Spike is in the pool on every Definitive map, not only in the modes that pay from it. A type whose art the map's theater lacks is also left out, so it never stands invisible: in the stock data the Civilian Armory, the Civilian Array and the `CITY19` mech bay are temperate only, and the `ABAN16` mech bay is snow only. The qualifying types are grouped into roles, and each role has a setting:

| Role | Types | Setting |
| --- | --- | --- |
| Hospital | `Hospital=yes` | Civic: at least 2 civilian buildings within 8 cells |
| Armory | `Armory=yes` or `GrantsVeterancy=` | Standalone: no civilian building within 6 cells |
| Mech bay | The Tech Mech Bay types (`CAMACH` supersedes `CITY19` and `ABAN16` when its theater art is present) | Industrial: a road or pavement cell within 3 cells beyond half the footprint |
| Oil derrick | An oil derrick type | Industrial |
| Income | `ProduceCashAmount=` above 0 (the Tiberium Spike) | Tiberium: a Tiberium cell within 4 cells beyond half the footprint and no civilian building within 6 cells; Standalone instead on a map with no Tiberium, or when no fair site beside a field passes |
| Silo | `Storage=` above 0 (the Civilian Silo) | Tiberium |
| Blue silo | `Storage=` above 0 with `InitialTiberium=Vinifera` (the OLL Tiberium Silo) | Tiberium: prefers Blue Tiberium fields when present, falling back to any Tiberium field |
| Water | `WaterBound=yes` (the Offshore Processing Platform) | Water: a clear water footprint touching at least one flat shoreline cell reachable from every start; skipped on maps without suitable water |
| Civilian Array | The array type | Standalone |
| Unit factory | `Factory=UnitType` (the Abandoned War Factory and OLL War Factory) | Industrial |
| Any other | One role per type, such as the Civilian Helipad | Civic |

A `TechBuilding=yes` structure with [`Storage`](/keys/storage/) above 0 placed for a neutral or civilian house — whether by this pass or from a scenario's `[Structures]` section — starts holding half of its capacity in Riparius Tiberium (`Storage / 2` bails).

`TechStructures` (1 to 8) is a maximum. Up to 4, a role gets at most one structure; above 4, at most two. On a [large map](/systems/map-generation/#huge-gigantic-and-colossal-maps) both the maximum and the number for each role grow with the area. The roles are shuffled once from the map's random sequence and each is offered a site before any role gets a second. On a two-start map, a role's first offer is placed as a mirrored pair, one on each side, when enough of the budget remains for every role still waiting; otherwise a structure is contested. A pair is placed whole or not at all. With three or more starts, a role that finds no site even to every start is placed between two neighboring starts instead, and those sites go to the starts that have had the fewest so far.

Sites are judged by land path distance from each start, counted in cell steps over ground a vehicle can cross. A cell blocked by rock, water, wall, tunnel, a building or a tree, or a height change of more than 2 levels without a bridge, blocks the path. Every site must be:

- at least 24 steps by path and 20 cells in a straight line from every start, so no tech structure stands in or beside a base, and reachable from every start;
- for a contested structure, within a spread of 3 steps or an eighth of the farthest distance, whichever is larger, between its nearest and farthest start; the most even site wins, then the one nearest the middle;
- for a structure shared by two neighboring starts, within that same tolerance between its two nearest starts; among sites whose two starts have had equally few, the most even wins, then the nearest;
- for a pair, nearer its own start, mirrored within that same tolerance, and close to 40% of the way from its owner to the other start;
- at least 12 cells from any other tech structure and at least `[General] TechStructureSpacing=` cells (default 32, held between 16 and 1024) from another of its role;
- on clear, flat, unprotected ground with no overlay (so a spike never stands on Tiberium or veins), with at least 3 open cells around the footprint, which also gives a unit factory a cell to put its units on.

A settlement (a site with at least 2 civilian buildings within 8 cells) takes one tech structure within 16 cells, or two when at least 16 civilian buildings stand within those 16 cells. A role with no passing site is skipped and the next role is offered instead, so a map may get fewer than `TechStructures`.

Generated map previews are cached under a name that carries a generator revision, so a cached preview from before a change to this pass is rebuilt rather than shown.

## Half plateaus

The next pass builds free-standing plateaus two levels high from [`HalfCliffSet`](/keys/halfcliffset/) and [`HalfCliffRamps`](/keys/halfclifframps/), each with two or three ramps on different sides. Regions always stand whole cliffs apart and no piece joins a half cliff to a full one, so a half plateau never takes part in the region pass: it takes level ground that is still open, with four open cells all round it, at least 18 cells from a start on the X or the Y axis. [`RegionSize`](/keys/regionsize/) gives the number wanted, about one for each 1800 cells at `100` and never more than 16, and a crowded map gets fewer.

The pass draws from a random stream of its own, so everything placed before it is the same with and without it. The hills leave the ground under and beside a half plateau level, and the ground cover keeps off its edges and ramps.

## Hills and ground cover

The hills come after all of the above. Cells beside a shoreline, a dry river or a cliff face are pinned down first, together with the ground a beach is to cover, and keep the heights they already hold, so the walk that follows cannot raise a hill into the water or bury an existing cliff. That walk then sweeps the map giving each cell a height drawn from the neighbors already settled, with [`Ruggedness`](/keys/ruggedness/) fixing both the size of each step and how far the walk may wander around it, and the terrain is finally stepped up or down one level at a time to meet the result, the smoothing system cutting slopes and ramps in as it goes. Below `Ruggedness=2` the walk is skipped and no cell is given an offset at all.

Ground cover is last. Each cell is first given four chances — green ground, rough ground, sand and woods — of which [`Vegetation`](/keys/vegetation/) scales the green and the woods alone, and those two are multiplied tenfold again along a shoreline; each cell is then rolled against the four in that order, the first to come up deciding what the cell gets. A cell is considered only while it is clear tile, carries no ramp and no overlay, has nothing standing on it and is not protected ground. A mutated map has its mold and crystal growths laid down before this, in numbers derived from the two size indices, and desert and mutated maps also get a scatter of loose rough ground first. The pass finishes by fixing up the transition tiles and littering the map with rock overlays.

A Pacific Northwest map is planted in another order. Its crystal patches come first, then its woods, each over rough ground and none starting within 15 cells of a start point. The green and rough patches then fill the ground between the woods. Sand is given a chance only within two cells of a river, dry ones included, where it forms gravel bars. Its beaches and swamp pools are laid before all of these.

### Ways and walls

Before the hills are raised, the pass lays roads and footpaths across the country. The hills leave the ground beside them level, and all that follows goes round them. It draws from a random stream of its own. A road of one lane and a footpath are made of single pieces: they run over plain ground and straight up and down plain slopes, and keep away from tiberium, houses, other roads and start points where they can. With [symmetry](/keys/symmetry/) every one of them has its copies on the other sides of the map.

**Coast ways.** A stretch of the shore of a lake or the sea becomes a [sea wall](/formats/theater-control/#walls-and-small-bridges) with a road or a footpath on it. A map gets one to four of them, by the length of its shores: one below 100 pieces of shore, two below 250, three below 500. Each is 8 to 45 pieces long, and one of fewer than 14 is always a footpath. The best place is a shore with a cliff or a mountain up to five cells behind it, then one near houses and roads, then capes and bays. From both ends a road leads to another road within 12 cells or out to open ground that every player reaches, and woods keep out of narrow ground between there and the nearest start point. A coast way keeps more than 14 cells from every start point and 20 from the next one, never passes between a boathouse or a cannery and its water, and none is laid that would make the shortest way between two start points shorter by more than a fifth.

**Roads along half cliffs.** One to three roads of 8 to 30 cells run along the foot of a half plateau, where one finds room.

**Joining roads.** One to three roads each join two places that lie at most 45 cells apart: settlements, the ends of coast ways, single houses, bridges of one or two lanes, and the edge of the map. Both kinds are fewer on small maps, and a road that finds no way is not laid.

**Retaining walls.** Where a road of any kind runs along the foot or the rim of a half cliff for at least five cells, with no more than one cell between, that part of the cliff becomes a retaining wall. A wall changes nothing about where units can go.

### Harbors

In a theater with a [`[Harbors]`](/formats/theater-control/#harbors-of-generated-maps) section the pass lays small harbors on straight stretches of the shores of lakes and the sea. A map has room for one below 15000 cells, for two below 30000 and for three from there on, and each is built with the chance the section gives. There are three sorts, and a map takes another sort for its next harbor where it can:

| Sort | What it is made of |
| --- | --- |
| Village | A quay of three to six cells with a wharf that turns along the shore at its end, floating docks, a breakwater, moored boats, a net shed and an ice house |
| Cannery wharf | A quay with a broad wharf, at most five cells from a cannery |
| Landing | A narrow wharf from the plain beach, a boat ramp, a float, a fuel shed and small boats |

The best place is near houses and has open water before it. The quay and the wharf come first, and each further part is added where it fits. A place at which too few of them fit is passed over. A quay may take the place of part of a sea wall that carries a road; it never lies on a footpath by the sea, at the mouth of a creek or at a river.

Every sort is checked before it is laid, and so is each part added to it. A harbor keeps 20 cells from every start point and 30 from the next harbor. It parts no ground, no way for hover units and no water. A way for ships three cells wide stays that wide, at least half the places for a shipyard round it stay free, and no way on land gets more than three steps longer. Its deck is one level above the water, is entered over the slope at its head alone, and has a way to it from open ground, from which hills, woods and creeks keep off. Boats block the cells they lie on and cannot be destroyed.

With [symmetry](/keys/symmetry/) every side of the map gets the same harbor, turned with it. The number for the size of the map is then divided by its sides, and is never below one harbor for each. Once the rest of the map stands, a harbor whose deck cannot be reached any more is taken back. The pass draws from a random stream of its own, and its lines in the debug log begin with `[HARBOR]`.

### Tunnels

A map of the Pacific Northwest may get a road [tunnel](/formats/theater-control/#tunnels) through one of its hills, or two when it has 11,000 cells or more. Some have no place for one. The two mouths lie on one level in straight cliffs, with free level ground before both. They are on opposite sides of the hill, 6 to 64 steps apart and up to 16 to the side, or on two sides next to each other, where the tunnel goes round the corner under the hill. A mouth takes three cells of cliff for one lane and four for two.

A tunnel is built only where it saves at least 15 cells of the way round, or, with two lanes, where it opens a way. Where no place on the map saves that many, the best one that saves 6 is taken. One with a single lane is never the only way. Mouths keep 18 cells from every start point. No tunnel is built that would make a way between two starts shorter by more than a third, or would change the part of the map that lies nearest to one player by more than four parts in a hundred. With [symmetry](/keys/symmetry/) a tunnel has its copies on the other sides of the map.

From each mouth a road as wide as its lanes leads to another road within 26 cells or out to open ground: a road of two lanes from a concrete portal, a road of one lane or a footpath from one of raw rock. The second tunnel of a map is of the other kind, or lies at least 70 cells away. Hills, trees and all that follows keep off the ground before the mouths. The tunnels are drawn from a random stream of their own, and a map without one is the same as before.

### Stepped escarpments

When a Pacific Northwest map is finished and found good, parts of its cliffs and half cliffs widen into [stepped escarpments](/formats/theater-control/#stepped-escarpments): the ground before them comes down from the rim in steps and shelves of rock, all closed to units. Only the low side gives up ground. A cliff of four levels keeps a face of two levels at the top, or loses its face altogether for a stretch in the middle; a half cliff loses its face from end to end. With its rim a full escarpment is 4 to 7 cells wide and a half one 3 or 4, and either is 8 to 64 cells long.

Up to six tenths of the length of cliff that has room gets one, mostly less: an escarpment begins and ends either on three straight cells of cliff or in an inner corner of a cliff that runs diagonally, from corner to corner. Room is plain ground, level or gently sloped, with open ground left before it; trees and field stones on it go. Escarpments keep two cells away from ramps, bridges, falls, tunnels, walls, roads, houses, water, Tiberium and its trees, and 20 cells from every start point. They stand before faces to the south and to the east, which the player sees, but for jogs of up to three cells. With [symmetry](/keys/symmetry/) they stand on every side, each with its copies.

An escarpment is not laid where it would part open ground, or make a way of three or five cells narrower than that. A nook of up to ten cells that it cuts off becomes rock as well. The escarpments are drawn from a random stream of their own.

### Rock slopes

Up to a sixth of the length of the cliffs that are left, and as much of the half cliffs, turns into [slopes of fallen rock](/formats/theater-control/#rock-slopes). A slope is 5 to 18 cells long, begins and ends on a straight piece of cliff, and leaves at least four cells of plain cliff to the next one. It keeps a cell away from ramps, bridges, falls, tunnels, walls, roads, houses, Tiberium and its trees, and 12 cells from every start point. The mouths of [tunnels](#tunnels), the hill over them and three cells of ground before them keep their cliffs and stay open as well.

A slope changes nothing about where units can go. Its foot does: where the ground before a slope is free, level and open for two cells more, one more cell becomes rock. Every full slope gets a foot where there is room, and four in ten half slopes. No foot is laid that would close a way or break up the open ground around it. With [symmetry](/keys/symmetry/) a slope has its copies on the other sides of the map, as nearly as the cliffs there are copies, and a foot lies only where the same cell on each other side has one too or is closed already, as the ground behind a full cliff is; half slopes hardly ever have one there. Half of the face that a stepped escarpment keeps becomes a slope in the same way, without a foot. In a theater without the pieces of escarpments a third of the cliffs become slopes. The slopes are drawn from a random stream of their own.

Where the theater has [other kinds of slope](/formats/theater-control/#other-kinds-of-slope), a slope is of one kind from end to end, and so are its copies. Then a third of the cliffs become slopes, or nearly half without the pieces of escarpments, and a slope is up to 24 cells long. The kind goes by what lies within six cells: forest comes mostly among trees, low plants on wet ground, grey gravel in the open and pale gravel by the sea. Fallen rock can come anywhere and has at least a fifth of the chances. The half slopes of these other kinds get a foot wherever there is room. The face an escarpment keeps has fallen rock alone.

Trees stand on about half of the cells of a forest slope that faces the viewer, tall ones at the bottom and lower ones on the rim, and on fewer of the others. Woods grow out from it for up to six cells, but not where a tree would hide the slope, nor within 20 cells of a start point. They close no way of one, three or five cells in width. With symmetry they stand on every side of the map or nowhere.

Now and then such a forest has given way in a [landslide](/formats/theater-control/#landslides): on six in ten maps whose width and height come to 200 cells or less, once or twice up to 280 and two or three times on larger ones, where there is room. It lies on a straight stretch of cliff that falls to the south or the east, with forest slope on both sides of it, and 24 cells or more from the next one. It is left out where it would close or narrow a way up to five cells wide. A map with symmetry has none.

### Beaches and swamp pools

The shores of the lakes and the sea of a Pacific Northwest map are divided into stretches of 8 to 20 cells, no two neighbors of one kind. The hills leave this ground level.

| Stretch | Chance | Width in cells | Ground |
| --- | --- | --- | --- |
| Sand beach | 45 in 100 | 2 to 6 | Sand |
| Stony beach | 25 in 100 | 1 to 3 | Sand with loose stones |
| Rocky coast | 30 in 100 | 1 to 3 | Rough ground with loose stones |

Along a stretch the width wanders by a cell at a time. Pieces of [`BeachPieceSet`](/keys/beachpieceset/) and of `[TileSet0107]` lie on the beaches, logs and kelp mostly on sand and shelves of rock mostly on rocky coasts. The pools of [`SwampPatchSet`](/keys/swamppatchset/) follow, in the lowest ground near still water and in woods, two or three together with a cell or two of green ground between them. A few trees stand in the bed of a dry river where Tiberium is within four cells.

None of this closes a way. A stone, tree, piece or pool is left out when the open ground around it would fall apart, or when the gap left beside it would be less than two cells wide.

### Creeks

The creeks come once the woods stand, and what follows goes round them. Only those that pass under a road are laid before the hills rise. A map gets about one for 9000 dry cells where [`WaterAmount`](/keys/wateramount/) is `50`, three fifths of that at `0` and seven fifths at `100`: at least one where there is room, and at most eight.

A creek is 12 to 70 cells long. It comes out at the foot of a mountain or a cliff, or in a wood on higher ground, and winds down to a straight stretch of shore, to a swamp pool, into a wood or into low green ground. Now and then a second creek joins it. It never runs uphill: it comes down a plain slope, and down a cliff as a fall, for which it cuts one cell through the stones behind the cliff's top. With [symmetry](/keys/symmetry/) every creek has its copies on the other sides of the map, and none of them falls or joins another.

Creeks keep 10 cells from every start point, three from bridges and from blossom trees, and one from roads, buildings, tiberium and veins, and they go round scorch marks. A road of single pieces is the exception: a creek passes under one at a right angle where the road runs straight on over three level cells. There a [small bridge](/formats/theater-control/#walls-and-small-bridges) takes the road across, and none other lies within four cells of it. The same creek comes to a second road only after 20 cells more. Where the map has such places, three creeks in five look for one within 30 cells of their source, and where one of them comes out or ends on open ground a wood grows round it. Half of the bridges for one lane and for footpaths are of logs, all others of stone. Creeks close no way, since units wade through them as over rough ground. No structure can be placed on a creek, no vehicle deploys into one there, no mine can be laid there, and no veins spread over it.

### Things beside the roads

The pass sets the lamps, poles, rails, signs, wrecks and boats of the theater's [`[Roadside]`](/formats/theater-control/#things-beside-the-roads) section on the finished ground, each with the side its line names towards the road.

| Where | What |
| --- | --- |
| Along a road at least 10 cells long | A row of poles on the side with more room, and a row of lamps on the other side where a house stands within 8 cells. A map has at most 24 of these lamps |
| Beside a road where the ground falls away or water begins, and at the ends of bridges | Rails, in at most 8 runs of 3 to 6 cells |
| Beside the other roads | One thing for 5 cells of road in a town and for 9 outside |
| Around the houses | One or two small things for each |
| Three or four cells off a dirt road | A camp or a wreck for 25 cells of road, at most 10 |
| On the beaches | A boat for 90 cells of sand |

A road belongs to a town where a house stands within 6 cells of it. With [`UrbanPresence`](/keys/urbanpresence/) at `0` a map has no towns, and its roads get what stands outside them. With [symmetry](/keys/symmetry/) the things around the houses and on the beaches have copies on every side of the map. The roads are not copies of each other, and a thing beside one has copies only where they lie beside a road as well.

A map gets at most 220 of these things. Each stands on level open ground, at least 14 cells from every start point and 2 from every building, and none where it would close a way. They are TerrainTypes, so they stay on a map that is saved.

### Undergrowth

The plants of the theater's [`[Undergrowth]`](/formats/theater-control/#undergrowth) section come last on a Pacific Northwest map, by the trees, the water and the tiberium already there. They stand in groups. A group begins most often on a beach or a bank, less often in a wood and seldom in the open, and the pools get theirs first. On ground within two cells of a creek the plants of the swamps grow beside its own. The tallest plant stands in the middle, the same plant never stands in two neighboring cells or beside itself in a line across the screen, and within two cells only where nothing else fits. One side of the group stays open. Along the water a group follows the bank, and round a fallen log stand the plants that like logs. Within two cells of tiberium most plants are changed ones and within five most are touched ones, with a few healthy ones among them.

A map gets at most one plant for 20 cells of the playable area and never more than 700, and fewer where [`Vegetation`](/keys/vegetation/) is below `50`. None stands closer than 13 cells to a start point, beside a road, on a ramp or on rock. No vehicle drives through a plant, so one that would close a way is left out like a stone.

At the feet of the mountains rough ground runs out in tongues one or two cells long. Boulders, shrubs, logs and young trees gather there in clumps of two to four, one for 3 cells along the foot and at most 160 on a map.

The trees change last. Most trees within two and a half cells of tiberium are changed ones, most within five and a half are touched ones, and single touched ones stand up to eight and a half cells away. The edge of this belt wanders by up to two cells. No two trees of one picture stand within two cells of each other and no two dead trunks within three: the second becomes another conifer. The pass neither adds nor removes a tree.

In a theater with an `[Undergrowth]` section the change ends there. Tiberium that grows still changes the trees and plants near it step by step, but [none of them becomes a blossom tree](/keys/enabled/#scope-tiberium-flora) or seeds tiberium.

### Badlands washes and mesas

A seasonal wash can flood once per storm. Two seconds of full rain fill the channel. Lighter rain takes longer. The water rises for three seconds while you can still cross. The channel then closes for twelve seconds, including the last three seconds when the water drains. It reopens even if the rain continues. Eight consecutive seconds of quiet weather let the next storm fill it again.

Ground units caught in the water head for the nearest reachable bank and wait safely if the way is blocked. You can still use bridge decks and hovercraft. The water stays visible when weather particles are off. The generator checks that every player can reach the main land with the channel closed.

Look for sandstone arches, bands of plum and ash on cliff rims and stepped divides away from the starts. Below `WaterAmount=65`, level ground can hold a bare salt pan. At `30` through `64`, a brine pool can occupy its centre. With the matching terrain tiles installed, roads can tunnel through mesas and a single freight line can cross a large map.

### Badlands crystal outcrops

On a Badlands map, the generator places large green and blue Tiberium outcrops against raised cliffs or on ledges backed by canyon walls. With [symmetry](/keys/symmetry/), each copy needs a suitable face. Where there is no suitable face, the generator skips the outcrop. The smaller Tiberium crystals that harvesters collect can still grow on flat ground.

### Xeno-plants

The plants Tiberium brings with it are listed in the `[XenoFlora]` section of `rules.ini`, on lines numbered from `1` to `300`. They are the very last thing a map gets, after its [bare places](#bare-places) are mended, and never grow on tundra and taiga. No setting of the generator turns them off; a rules file without the section has none. Each line has seven fields:

| Field | Value |
| --- | --- |
| Species | A word of your own, at most 15 letters, digits and underscores |
| Size | `L` for a full-grown plant, `M` for a middle one, `S` for a young one |
| Sprites | Up to eight TerrainTypes that show it from different sides, joined with `+` |
| Height | `1` to `200`: the height of its picture in pixels |
| Weight | `1` to `100`. For `L`: how often a map gets the species, unless it grows by `shore` alone or in a `bluefield`. For `M` and `S`: how often that size is taken for the company of a big one |
| Where | `tiberium` for within five cells of Tiberium, `close` for within two, `water` for a swamp and the banks of a river, a lake or a creek, `shore` for within two cells of water, the sea included and a dry river not, `bluefield` for the heart of a field of blue Tiberium. Several are joined with `+` |
| Blocks | `yes` for a plant as solid as a tree, `no` for one units pass through |

A species needs an `L` line and one of the other two. A line with a fault is left out and named in the debug log.

A map gets two or three species. They stand in colonies of three to seven plants of one species: a big one with middle and small ones within three cells of it, no two solid ones side by side, and neighbors of one size from different sides. A Tiberium field of at least 6 cells has one colony, from 30 cells on up to two and from 90 on up to three, and in three cases out of five a lone young plant a little further out. Up to two more colonies stand by the water. The big plants of two colonies are at least 10 cells apart. A colony that finds no such place is left out.

Species that grow by `shore` alone are not drawn: they are on every map with at least 10 free cells along its water, whatever else it gets. They have one to twelve colonies, the more the longer the shores are. On a map with [symmetry](/keys/symmetry/) the cells and the colonies are counted on one side, and the other sides have their copies.

Species that grow in a `bluefield` stand alone. Every field of at least 6 cells of Cruentus or Vinifera gets one, in the cell with most of the field round it and at least 6 cells from a start: a young one, from 25 cells on a middle one and from 60 on a big one, or a less grown one where that would close a way. A field that is its own mirror image on a map with [symmetry](/keys/symmetry/) has two or four. It replaces the Tiberium of its cell. With [`SpawnsTiberium`](/keys/spawnstiberium/) and [`TiberiumToSpawn`](/keys/tiberiumtospawn/) in its TerrainType it feeds the field as a blossom tree does.

Like the undergrowth they keep off the starts, the roads, ramps and rock, and one that would close a way is left out. They have copies on every side of a map with [symmetry](/keys/symmetry/). The pass draws from random numbers of its own, so the rest of a map is the same with and without the section.

```ini title="rules.ini"
[XenoFlora]
1=sail,L,XSAIL1+XSAIL2+XSAIL3,65,10,tiberium,yes   ; the sprites are TerrainTypes
2=sail,S,XSAIL4+XSAIL5,27,8,tiberium,no
```

The key [`LivingRound`](/keys/livinground/) makes such a plant move.

## Bare places

The last pass looks for places no tile covers. A step in the ground that faces the viewer needs a piece that brings a picture of its wall, and where there is none the black behind the map shows. The pass finds such steps from the heights of the cells and from the rows of pixels each tile picture fills, and tries these mends in turn: new cliff pieces on the ground as it is, raising the low ground until a cliff fits, lowering the high ground, and putting back the cells a piece lost to rock laid over it. Where none of them fits, a wall is laid over the shore or road cell at its foot. Water, shores, roads, bridges, buildings, resource overlays that are not Tiberium and the ground round a start otherwise keep their places, so high ground that touches a shore steps back from it. On a symmetric map every copy of a cell moves up or down with it, but the cliff pieces at the rim can differ from copy to copy. Tiberium goes only from the cells that got a piece or a ramp. The bank a narrow elevated bridge's head was laid over comes back where the step it left faces the viewer.

A mend may cut off a nook of up to 16 cells, or of up to 160 on ground that no start can reach on foot or over a bridge. It is not made when it would part two starts, take the end of a bridge from its bank, close the ground beside a building, or cut within two cells of a slope. A slit left for that reason stays. The map is laid out again when one hole of 200 pixels or more stays open, or more than 200 pixels in all on a map of 175 by 175 cells or fewer; on a larger map the second number grows with the area. The [placement rules](#placement-rules) say how often that is done.

The pass draws no random numbers and changes nothing on a map without bare places. It reads the outlines of the tile pictures, so players need the same tile files to get the same map. The debug log has one line for it, `[RMG] holes found=.. mended=.. left=.. left_px=.. largest=.. cells=.. pictures=..`; the last number is a sum over the pictures it read and is the same for players whose files are.

## What the theater must supply

The generator carries no terrain artwork of its own; it works entirely through the roles a theater control file declares. The table groups those roles by the pass that needs them, so a modder adding or renumbering tile sets can see which part of generation a missing role would reach. [Theater control files](/formats/theater-control/) explains how a `[General]` role is resolved to a live tile index.

| Pass | Roles it consults |
| --- | --- |
| Water and ice | [`WaterSet`](/keys/waterset/), the shore, waterfall and swamp sets, [`Ice1Set`](/keys/ice1set/), [`Ice2Set`](/keys/ice2set/), [`Ice3Set`](/keys/ice3set/), [`IceShoreSet`](/keys/iceshoreset/) |
| Regions, cliffs and ramps | The cliff, slope and ramp sets, [`CliffRamps`](/keys/clifframps/) among them |
| Dry river beds | [`DryShoreSet`](/keys/dryshoreset/), [`DryRiverSet`](/keys/dryriverset/) |
| Mountains | [`MountainSet`](/keys/mountainset/) and the `[Mountains]` section |
| Half plateaus | [`HalfCliffSet`](/keys/halfcliffset/), [`HalfCliffRamps`](/keys/halfclifframps/) |
| Settlements | [`PavedRoads`](/keys/pavedroads/), [`PavedRoadEnds`](/keys/pavedroadends/), [`DirtRoadCurve`](/keys/dirtroadcurve/), [`DirtRoadJunction`](/keys/dirtroadjunction/), and the pavement and median sets |
| Small towns and the buildings that stand alone | The `[Town]` section, whose buildings are BuildingTypes of the rules, and the sets of two-lane and one-lane road |
| Ways and walls | `[TileSet0104]`, `[TileSet0105]`, `[TileSet0108]`, `[TileSet0109]` and `[TileSet0111]` |
| Harbors | The `[Harbors]` section, whose boats and sheds are TerrainTypes and BuildingTypes of the rules, `[TileSet0108]` and `[TileSet0170]` to `[TileSet0173]` |
| Farms | `[TileSet0160]` to `[TileSet0169]` and the `[Farms]` section, whose buildings and things are BuildingTypes and TerrainTypes of the rules |
| Tunnels | `[TileSet0103]` to `[TileSet0105]`, `[TileSet0115]` and `[TileSet0116]` |
| Beaches and swamp pools | [`BeachPieceSet`](/keys/beachpieceset/), [`SwampPatchSet`](/keys/swamppatchset/), and the sand and rough sets. `[TileSet0107]` holds further beach pieces |
| Ground cover | The green, rough, sand, rock, mold and crystal sets |
| Creeks | `[TileSet0106]`, `[TileSet0110]` where one crosses a road, and the shore and cliff sets a mouth or a fall is laid into |
| Things beside the roads | The `[Roadside]` section, whose things are TerrainTypes of the rules |
| Undergrowth | The `[Undergrowth]` section, whose plants are TerrainTypes of the rules |
| Xeno-plants | None. Their `[XenoFlora]` section and their TerrainTypes are in the rules |

Tile artwork is trimmed as a map is read, by counting how many cells use each type and discarding the artwork of every type the count leaves at zero. A generated map places most of its tiles after that count has been taken, which is what [`RequiredForRMG=yes`](/keys/requiredforrmg/) exists for: it exempts a set from the trim, but only on a map the loader knows is generated, and recognizing the `.SED` extension is what tells it that.

## Handing the map over

When the last pass finishes, the vein and tiberium growth and spread systems are started, the working grid and the region records are thrown away, the map's overpass and radar image are computed, and the finished map is handed back to the scenario load already in progress.

Only then do the multiplayer fixups run. They are deliberately held back while a generated scenario is being read, because until generation finishes there is nothing for them to work on: each house's starting force is created at the start waypoints the generator wrote, [crates](/systems/crates/) are scattered if the session asked for them, and computer houses take their credit multipliers. A generated map is an ordinary scenario from that point on.

In a network match every machine builds the map by itself, so each one also takes a checksum of the ground it built, before the fixups: every cell's tile, height, overlay and smudge, the trees, the buildings and the waypoints. Lighting and the frames of the veins are left out. The checksum is part of the identity the machines compare before the first frame, together with the build and the rules, and it is written to the debug log on a line that begins `Match identity:`. Machines whose ground differs are refused with the message that the other players have a different version of the game.

Two lobby-side reads happen before any of this and are worth naming here, because both look at the seed file rather than at a map. The multiplayer and skirmish lobbies check that the chosen scenario has somewhere to put everybody by counting its `[Waypoints]` entries, and fall back to reading [`NumPlayers`](/keys/numplayers/#scope-random-map-generation-2) when it has none — which is always true of a seed file, whose start points do not exist until the map is generated. And a saved seed is identified, both in the lobby and in the dialog's preview cache, by a digest taken over the settings that stops short of [`UseTransitions`](/keys/usetransitions/): two seeds differing in nothing but that flag are treated as the same map.
