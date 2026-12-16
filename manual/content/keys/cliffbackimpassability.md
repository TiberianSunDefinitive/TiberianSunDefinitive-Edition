---
key: CliffBackImpassability
summary: Mode that turns a cell standing a cliff step below a neighbor into rock.
see_also: [Land, NoUseTileLandType, HalfCliffSet]
when_omitted:
  kind: value
  value: "0"
---

```ini title="rules.ini"
[General]
CliffBackImpassability=2
```

`0` skips the rule. `2` is the only value that changes anything: it replaces the cell's [land type](/reference/enums/land-type/) with `Rock`, which is what the movement cost table and the buildable test then read. Any other value runs the height test and then does nothing with the result. The setting is kept as a single signed byte, so a figure outside `-128` to `127` wraps before it is compared.

The test asks whether a neighbor stands at least a full cliff step — four height levels — above the cell. Six neighbors are examined, and the list is not the eight cells around it: the cells at `(0,-1)`, `(-1,0)`, `(+1,-1)`, `(-1,+1)` and `(+1,+1)` are tested, along with `(+2,+2)` two steps away, while the cells at `(+1,0)`, `(0,+1)` and `(-1,-1)` are never consulted.

The rewrite is the last step of a cell's attribute pass, so it overrides whatever earlier rules decided. Which land types it may overwrite depends on how the cell reached that point. A cell carrying an overlay that reports `Wall` or `Railroad`, or one set to [`NoUseTileLandType=yes`](/keys/nousetilelandtype/), is rewritten whatever land type the overlay gave it; a cell whose tile turned out to hold no artwork at that subtile has already been reset to `Clear` and is rewritten too. On the ordinary path only `Clear`, `Water`, `Beach` and `Ice` are rewritten, so a cell already reporting `Road`, `Rough`, `Tiberium`, `Weeds`, `Tunnel`, `Wall` or `Railroad` from its own tile keeps what it had.

At `2` the same rewrite also runs for the row behind a half cliff. There the test is narrower: the cell must be flat, and one of five neighbors must be a rock cell of [`HalfCliffSet`](/keys/halfcliffset/) or [`HalfCliffRamps`](/keys/halfclifframps/) standing at least two levels above it. The five are the six above without `(+2,+2)`: ground two levels up there does not cover the cell. A plain two-level step with no such tile changes nothing, and a slope cell is never rewritten, which keeps the lane of a half ramp piece open.
