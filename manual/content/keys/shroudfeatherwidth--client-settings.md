---
key: ShroudFeatherWidth
scope: client-settings
label: "Soft edge width"
when_omitted:
  kind: value
  value: "0.5"
---

Read from `[Video]` as a width in cells and clamped to `0.5` to `4.0`. It sets how wide the soft edge of the shroud and the fog of war is drawn over explored ground. Up to `1.2` it widens the one-cell edge; past `1.2` a wider fade is added on the explored side, to about two and a half cells at `4.0`, never darker than the `1.2` edge where explored ground meets the shroud. A lone unexplored cell and thin unexplored strips stay fully black at every width. At the wide settings, explored ground narrower than the fade darkens toward the shroud, and a thin darker rim follows the outline of the explored area. The radar and the interface do not change. The options slider "Soft edge width" (Video, Shroud) moves in steps of `0.1` and writes it back to `sun.ini`.
