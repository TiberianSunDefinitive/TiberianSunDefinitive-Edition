---
key: TemperateOccupationBits
summary: Which of a cell's three infantry standing places a terrain object fills in every theater but snow.
see_also: [SnowOccupationBits, Foundation]
when_omitted:
  kind: value
  value: "7"
  note: All three standing places are filled, which is also the figure that makes the cell fully blocked.
---

A cell has five sub-positions, and only three of them can hold a man: the north-east, the south-west and the south-east. This figure is a set of three bits, one per standing place, and the object fills each place whose bit is set — `1` for north-east, `2` for south-west, `4` for south-east. `6` therefore leaves the north-east corner open and blocks the other two.

```ini title="rules.ini"
[MYROCK]                     ; example boulder that infantry can squeeze past
TemperateOccupationBits=4    ; only the south-east standing place is filled
SnowOccupationBits=4
```

The figure has a second effect that is not read bit by bit. A cell holding a terrain object is classed as fully blocked when the figure is exactly `7`, and as partly blocked for any figure from `1` to `6`. The two classes are crossable by different [movement zones](/reference/enums/movement-zone/), so moving off `7` changes which of them can cross the cell: `Infantry` gains it, while `Destroyer`, `AmphibiousDestroyer` and `Subterannean` lose it. `InfantryDestroyer` and `Fly` cross either class, and `Normal`, `Crusher`, `Amphibious` and `AmphibiousCrusher` cross neither.

At `0` the object is ground cover, such as a fern or a crack in the ground. Its cell is classed as if the object were not there: every vehicle and infantryman passes, aircraft land on it, and structures, walls and pavement are placed on it. What is built there takes the object off the map; only a mine leaves it.

The figure applies in the temperate and Pacific Northwest theaters. [`SnowOccupationBits`](/keys/snowoccupationbits/) is consulted in the snow theater, and a type that sets one without the other behaves differently there.

An object larger than one cell fills the same places in each cell of its [`Foundation`](/keys/foundation/#scope-terraintype).
