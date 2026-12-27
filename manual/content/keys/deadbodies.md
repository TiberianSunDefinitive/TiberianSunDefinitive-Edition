---
key: DeadBodies
summary: The corpse animations left where an infantryman finishes a death sequence.
see_also: [InfDeath, Doggie, InfantryExplode, FlamingInfantry]
when_omitted:
  kind: value
  value: ""
---

```ini title="rules.ini"
[AudioVisual]
DeadBodies=MYDEATH_A,MYDEATH_B ; AnimTypes registered in [Animations]
```

An infantryman who plays a death sequence to its last frame has one entry created at his center and is then deleted. Two deaths reach it: the gun death a warhead with [`InfDeath=1`](/keys/infdeath/) causes and the explosion death `InfDeath=2` causes. The engine also lists a second explosion death and a grenade death, but nothing ever starts either one, and the fire death is taken only by a [`Doggie=yes`](/keys/doggie/) infantryman, who is deleted without a corpse. The entry is drawn from the whole list with equal weight, and an empty list leaves no corpse.

Most deaths never get this far. A soldier who was already falling and comes down in water, a prone [`Cyborg=yes`](/keys/cyborg/) infantryman and a jumpjet infantryman are all deleted before a sequence is chosen at all, and several of the `InfDeath` cases delete the soldier outright as well, so the corpse list covers only the deaths that are animated where the soldier stood.

:::caution[The value is cut off after 127 characters]
A corpse list is easy to lengthen, and the line is copied into a 128-character buffer before it is split on commas. Everything past that point is discarded silently, and the half-name the cut leaves behind becomes an animation in its own right — one with no artwork — occupying a slot in the list.
:::
