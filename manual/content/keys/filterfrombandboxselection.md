---
key: FilterFromBandBoxSelection
summary: Leaves this type out of mixed drag-box selections unless Alt is held or the selection already includes one.
see_also: [FilterBandBoxSelection, BoxSelectSkipsHarvesters]
when_omitted:
  kind: value
  value: "no"
---

When `FilterFromBandBoxSelection=yes` is set on a vehicle, infantry, aircraft, or building type in `rules.ini`, a drag box handles it as a filtered type while [`FilterBandBoxSelection`](/keys/filterbandboxselection/) is enabled:

- A new drag box containing both filtered and unfiltered selectable objects selects only the unfiltered ones.
- A new drag box containing only filtered selectable objects selects them.
- A drag box that adds to the current selection (holding the Select modifier, Shift by default) adds filtered objects only if the current player selection already contains a filtered object.
- Holding Alt skips the filter for that drag.

After filtering, the game plays the selection voice of the first newly selected object that passes the filter, in selection order. Selection triggers still run while voices are muted during the sweep; if no new object passes or remains valid after triggers run, nothing speaks. Adding to a selection with Shift does not re-acknowledge objects that were already selected.

`SelectView` ignores this key and keeps its existing eligibility and voice behavior. Definitive's `rules.ini` sets `FilterFromBandBoxSelection=yes` on transports (`APC`, `SAPC`, `ORCATRAN`, `TRNSPORT`, `DSHP`, `BUS`, `LOCOMOTIVE`, `TRAINCAR`, `CARGOCAR`, `PICK`, `CAR`, and `WINI`).

Saves store this key from save format `0x000255`. Older saves load with it set to `no`.
