---
key: LivingRound
summary: Seconds in which a terrain object goes once through its frames, over and over.
see_also: [IsAnimated, AnimationRate, IsLightEnabled]
when_omitted:
  kind: value
  value: "0"
---

With a value above `0` the frames of the terrain object's picture are one endless round of movement instead of the stages of its decay. The first half of the frames in the SHP file are the plant, the second half their shadows in the same order. `0` leaves the object as it is without the key.

```ini title="rules.ini"
[MYPLANT]   ; example TerrainType
LivingRound=6.5
```

Each object starts its round at another place and takes up to 12 percent more or less time for it. Both follow from its cell, so neighbors never move in step. The round stands still while the game is paused. With HD artwork every frame passes gradually into the next one; with the 8-bit pictures the frames change one by one.

This is a matter of the picture only. It costs the match no random numbers, is not stored in saves and is the same with and without the key for the game's checksums.

Such a picture is drawn with the unit palette in the light of its cell, in every theater. Tiberium does not change it, and an object that is shot to pieces simply disappears. The SHP file and its TC32 twin have to lie loose in the game folder. They are read when a map with the object on it is loaded, or when it is first drawn, and given back with the map.
