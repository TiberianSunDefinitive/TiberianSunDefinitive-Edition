---
key: GasVent
summary: Makes a terrain object a ground vent whose puffs of Tiberium gas hurt infantry a little.
see_also: [Damage, Rate, Reach, Floor, TiberiumProof]
when_omitted:
  kind: value
  value: "no"
---

A terrain object with `GasVent=yes` lets off a puff of gas now and then. A puff lasts four seconds, and once in each of them the infantry within reach loses a little strength. How much, how often and how far is set by [`[GasVents]`](/formats/theater-control/#ground-vents) in the theater's control file. Without that section, or with `Damage=0` in it, the vent is harmless.

```ini title="rules.ini"
[MYVENT]   ; example TerrainType
GasVent=yes
```

The gas stays on the vent's own height level and never takes the last of a soldier's strength. It spares vehicles, aircraft, structures and [cyborgs](/keys/cyborg/), creatures with a [`Habitat`](/keys/habitat/) or a [`WildBehavior`](/keys/wildbehavior/), and everybody [Tiberium does not hurt](/systems/tiberium/#damage). Nobody is credited with the damage and no attack is announced. Soldiers react as to any hit without a shooter: they crouch, and idle ones of a computer player step aside. Nobody looks for a way round the vents.

The moments of the puffs follow from the game frame and the vent's cell, so they are the same for every player and after loading a game. The value is read from the rules on every load and is not stored in saves. Only the Pacific Northwest theater has vents.
