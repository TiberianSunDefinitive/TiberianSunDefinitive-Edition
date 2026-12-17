---
key: BridgeExplosions
summary: The explosions that accompany a bridge span coming down.
see_also: [MetallicDebris, BridgeStrength, C4Warhead]
when_omitted:
  kind: value
  value: ""
---

```ini title="rules.ini"
[AudioVisual]
BridgeExplosions=MYBLAST1,MYBLAST2 ; AnimTypes registered in [Animations]
```

A collapsing span gets at most one explosion roll in each three-by-three block of map cells. The roll succeeds 95% of the time. The game picks one animation from the list, offsets it by up to 25 leptons along each axis at deck height and delays it by one to five frames.

A stock bridge throws [metallic debris](/keys/metallicdebris/) with half its blasts. A narrow steel truss throws it with every blast. A narrow concrete deck throws none.

Falling elevated sections hit the units underneath when they land, even with damage effects turned off. Infantry die. Vehicles lose 75% of their maximum strength, rounded up. A vehicle with 400 maximum strength takes 300 damage even if it has only 200 left. A unit that clears the landing cell in time escapes. Nearby pieces that hit water can share a splash.

:::caution[An empty list also suppresses the wreckage]
This is one of the few animation lists the engine checks the length of, so leaving it empty is silent rather than fatal. The check gates the whole branch, though — the metallic debris is thrown inside it — so a bridge that has no explosion to show throws no wreckage either.
:::
