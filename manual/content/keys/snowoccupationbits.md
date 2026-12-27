---
key: SnowOccupationBits
summary: Which of a cell's three infantry standing places a terrain object fills in the snow theater.
see_also: [TemperateOccupationBits, Foundation]
when_omitted:
  kind: value
  value: "7"
  note: All three standing places are filled, which is also the figure that makes the cell fully blocked.
---

The figure is read exactly as [`TemperateOccupationBits`](/keys/temperateoccupationbits/) is, and that page covers which bit fills which standing place, the whole-value test that decides whether infantry may path through the cell, and the way a larger object marks every cell it stands on.

Which of the two is consulted comes from the scenario's theater: this one in snow, the temperate one in every other theater. Marking the standing places and classing the cell as fully or partly blocked both use that figure.

```ini title="rules.ini"
[MYROCK]                     ; example boulder that infantry can squeeze past
TemperateOccupationBits=4    ; only the south-east standing place is filled
SnowOccupationBits=4
```
