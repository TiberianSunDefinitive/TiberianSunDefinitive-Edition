---
key: ColorList
summary: The colors a spark or railgun particle is created from, and blends through when it is created black.
see_also: ["ColorSpeed", "StartColor1", "StartColor2", "BehavesLike"]
when_omitted:
  kind: value
  value: ""
---

```ini title="rules.ini"
[MYSPARK] ; a ParticleType registered in [Particles]
BehavesLike=Spark
MaxEC=500
XVelocity=10
YVelocity=10
ZVelocityRange=15
ColorList=(255,255,255),(200,200,80),(200,10,10),(0,0,0)
ColorSpeed=.13
```

Each entry is a parenthesized red, green and blue triplet, and the parentheses are part of the grammar rather than decoration: the first character of every red component and the last character of every blue one are discarded before the numbers are converted. `(255,255,255)` therefore reads as white, while the same triplet written without brackets reads as `55,255,25`. Values are counted off in threes from the start of the line regardless of where the brackets fall, so a triplet with a component missing shifts every color after it. Components are stored in one byte each, so 256 reads as 0 and 300 as 44.

Only the two behaviors that are plotted as a single lit pixel — [`Spark` and `Railgun`](/keys/behaveslike/#scope-particletype) — are drawn from the list. Each particle is created at the first entry, or at the color picked out of [`StartColor1`](/keys/startcolor1/) and [`StartColor2`](/keys/startcolor2/) where either of the two is not black. A particle created at any color but black keeps it and only darkens as its lifetime runs out; the rest of the list is not drawn.

One created black slides along the list instead: it holds a position between two neighboring entries, moves along it at [`ColorSpeed`](/keys/colorspeed/), and is drawn as the mix of the two at that position. The first pair runs from black to the second entry, and thereafter from one entry to the next until the last pair, which is where the particle stays for the rest of its life. A list of one entry leaves a black particle black, and an empty list draws every particle black whatever the two start colors say.

:::caution[The list is emptied by any later rules layer that reopens the section]
Unlike every neighboring setting, the list is not read against its current contents: a section that does not carry this key clears it. A map's rules overrides or an expansion rules file that opens the particle's section to change one unrelated value therefore discards the colors, and every spark or railgun particle of that type is drawn black. Repeat the whole list in every layer that names the section.
:::
