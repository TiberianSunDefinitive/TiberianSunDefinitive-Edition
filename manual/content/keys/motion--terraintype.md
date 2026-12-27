---
key: Motion
scope: terraintype
summary: "Chooses how the HD picture of a terrain object moves."
when_omitted:
  kind: computed
  note: "`sway` for a type that burns (`IsFlammable=yes`), unless it is animated, stands in water or spawns Tiberium, else `none`. A plant that Tiberium has touched or changed sways a little, and a pod breathes."
---

| Value | The picture |
| --- | --- |
| `none` | Stands still. |
| `sway` | Bends in the wind and its gusts. |
| `breathe` | Swells about its foot, by 2.5 percent in width and 1.5 in height, slowly in and quicker out, once in 4 to 7 seconds. The top follows the foot. |
| `writhe` | Waves run up it and shift it to the side, by 3 to 4 percent of its height at the top, in 3 to 5 seconds. |

The foot never moves. Each cell has a time of its own, so neighbors do not move in step. [`MotionAmount`](/keys/motionamount/) makes the movement stronger or weaker.

The key counts in the GPU world view while the object is drawn from an HD picture ([`HdArtwork`](/keys/hdartwork/)). The 8-bit picture moves as if the key were omitted. In a theater with art of its own, such as the Pacific Northwest, the painted shadow moves half as much as the picture; elsewhere it stands still. The movement is drawing alone and stops while the game is paused.

A theater can name types too, in the [`[Motion]` section](/formats/theater-control/#movement-of-hd-plants) of its control file. That line counts instead of both keys while the theater is loaded.
