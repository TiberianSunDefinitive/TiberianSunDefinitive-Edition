---
key: IsAnimated
summary: Terrain object that plays through its artwork instead of holding a single frame.
see_also: [AnimationRate, AnimationProbability, SpawnsTiberium]
when_omitted:
  kind: value
  value: "no"
---

The flag turns on three separate behaviors at once.

Once per frame, an object of the type whose animation is stopped rolls against [`AnimationProbability`](/keys/animationprobability/) to start it again, and a successful roll returns the object to its first frame and sets the pace from [`AnimationRate`](/keys/animationrate/). The frame drawn is then the animation's own, which displaces both the damaged frame an ordinary terrain object shows below two health and the crumbling frames a dying one shows. And the object stops writing its silhouette into the depth buffer for as long as the flag is set, so that a shape changing from frame to frame cannot stamp a stale outline there.

```ini title="rules.ini"
[MYTREE]              ; example blossom tree
IsAnimated=yes
AnimationRate=3
AnimationProbability=.02
SpawnsTiberium=yes
```

The artwork ends in the middle of the shape file, where the shadow frames begin. There the object returns to its first frame and stops until the next roll succeeds, and a [`SpawnsTiberium=yes`](/keys/spawnstiberium/) one seeds the ground as it does so. An object that spawns no Tiberium does not stop when its [`AnimationProbability`](/keys/animationprobability/) is `1` or more: it starts over at once.
