---
key: MoveFlash
summary: The animation dropped on the cell a move order points at.
see_also: [YSortAdjust]
when_omitted:
  kind: value
  value: none
---

```ini title="rules.ini"
[AudioVisual]
MoveFlash=MOVEFLSH ; an AnimType registered in [Animations]
```

The animation is raised at the ordered cell, lifted to the local ground height or onto the bridge deck if there is one, each time the player gives a move order that is allowed to speak. It is the marker under the cursor rather than anything the moving object carries, so one is dropped per order however many objects took it. With no animation named the order is given without a marker.

In a game played against other machines — over a network or the Internet — the marker appears only on the machine of the player who gave the order, so it is kept apart from everything the machines share. It is given an identifier from outside the scenario's own sequence, taken straight back out of the ordinary animation list, and stepped from a separate list that only those game types walk. It carries a sort adjustment of `-5000` of its own, the animation type keeps the [`YSortAdjust`](/keys/ysortadjust/) it states, and the marker uses up none of the match's random numbers. A campaign mission and a skirmish take the ordinary path.

Such a game uses the animation the rules files name. A map's own `MoveFlash=` is read in a campaign mission and a skirmish only.

:::caution[Name a type that only plays]
An animation that does damage, marks the ground or creates another animation would do so on that one machine alone, and a game against other machines then falls out of step.
:::
