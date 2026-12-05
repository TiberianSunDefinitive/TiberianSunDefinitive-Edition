---
key: PaveRemove
scope: buildingtype
label: "Remove pavement"
when_omitted:
  kind: value
  value: "no"
---

Read only under the Definitive ruleset, and only on a type with [`PaveLevels=yes`](/keys/pavelevels/). At `yes` the type only clears pavement instead of laying it: it takes the same pad, price per cell, build time and strokes, a click clears the cell under the pointer and a drag clears a rectangle, each cleared cell paid at the cell price, and the pad stays on the cursor. The pavement tile and its edge pieces go back to bare ground, no ground is moved, and pavement under walls and structures stays. Computer players never build it. Saves carry the value from format `0x00023D`; an older save loads with it off.

The game's own data sets it on no type. A player removes pavement by holding Alt while a Pavement pad (`PaveLevels=yes`, `PaveRemove=no`) is on the cursor, which turns the same brush into Remove Pavement for as long as Alt is held. The key stays for mods and for saves from 26.12.1 and 26.12.2, whose Remove Pavement type keeps working.
