---
key: DryShoreSet
summary: Forty-two-tile set of the banks of a river without water.
see_also: [DryRiverSet, ShorePieces]
when_omitted:
  kind: value
  value: "-1"
  note: The theater has no dry rivers. Every river of a generated map holds water.
---

Each bank is the twin of the piece with the same number in [`ShorePieces`](/keys/shorepieces/) and has its shape. The random map generator lays a river with water first. On a Pacific Northwest map whose [river is to be dry](/systems/map-generation/#the-sea-and-dry-rivers-of-the-pacific-northwest) it then exchanges every shore tile for its twin and every water tile for one of [`DryRiverSet`](/keys/dryriverset/). Ground units cross the banks wherever the artwork's land type is not rock.

```ini title="PACIFNW.INI"
[General]
DryShoreSet=82
DryRiverSet=83

[TileSet0082]
SetName=Dry River Banks
FileName=DBANK
TilesInSet=42
AllowTiberium=true
RequiredForRMG=true
```

The two roles count only together. When one of them is missing, holds fewer tiles than its wet twin, or shares a tile with the other or with the wet sets, neither is used and the debug log has a `[COAST] ERROR` line with the numbers of both. The generator lays their tiles after the artwork is trimmed, so both sets keep theirs on a generated map unless they say [`RequiredForRMG=no`](/keys/requiredforrmg/).
