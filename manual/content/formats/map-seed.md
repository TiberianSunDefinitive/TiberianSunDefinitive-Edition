---
format_id: map-seed
title: Map seed files
summary: Stores random-map generator inputs in a `[RandomMap]` section.
kind: file
filenames:
  - "*.SED"
key_scopes:
  - file: map seed file
    section:
      kind: literal
      name: RandomMap
source_files:
  - code/mapgen.cpp
  - code/scenario.cpp
---

The random-map dialog reads and writes one `[RandomMap]` section. Scenario loading recognizes the `.SED` extension, loads the section, and generates a map from its values.

```ini title="MyMap.SED"
[RandomMap]
Description=Four-player temperate map
Width=1
Height=1
NumPlayers=4
Seed=12345
```

[`Width`](/keys/width/) and [`Height`](/keys/height/) are size indices from `0` through `6` rather than cell counts. An index from `0` through `3` is read as a fraction of the way between a smallest and a largest size — `0`, one third, two thirds, then `1` — and [`NumPlayers`](/keys/numplayers/) decides which pair of figures those two ends are. The table gives both ends for every player count the generator carries figures for; width and height are drawn from identical tables, so the same index written for both yields the same number of cells each way. Neither index means a size on its own, which is what the table is there to settle: `Width=3` is 100 cells for two players and 175 for eight.

| `NumPlayers` | Cells at index `0` | Cells at index `3` |
| --- | --- | --- |
| 2 | 50 | 100 |
| 3 | 65 | 115 |
| 4 | 75 | 128 |
| 5 | 85 | 140 |
| 6 | 100 | 160 |
| 7 | 120 | 170 |
| 8 | 135 | 175 |

An index of `1` or `2` lands one third or two thirds of the way between the two ends and is truncated to a whole number. The indices above `3` name a side of their own, the same for every player count:

| Index | Name | Cells |
| --- | --- | --- |
| `4` | Huge | 230 |
| `5` | Gigantic | 350 |
| `6` | Colossal | 480 |

The build offers the steps up to Gigantic, and an index past the last step offered is read as that last one, so `6` gives a side of 350. [Random map generation](/systems/map-generation/#huge-gigantic-and-colossal-maps) covers what else changes on these maps.

The figures that come out are written as the playable area, the region `[Map] LocalSize=` declares; the playfield the generator writes around it, `[Map] Size=`, is four cells wider and twelve taller.

Every setting is held to its legal range as the file is read, on the scenario path as well as in the dialog; only a [`Seed`](/keys/seed/) of `-1` stays as it is where a scenario starts from the file. A `NumPlayers` below `2` takes the row for `2` and one above `8` the row for `8`.
